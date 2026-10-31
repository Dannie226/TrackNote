package storage

import (
	"bufio"
	"crypto/aes"
	"crypto/cipher"
	"crypto/hmac"
	"crypto/sha256"
	"crypto/subtle"
	"encoding/binary"
	"errors"
	"hash"
	"io"
	"slices"
)

type Decrypter struct {
	r io.Reader

	iv       [12]byte
	blockNum uint32
	block    cipher.Block
	hasher   hash.Hash

	buf        []byte
	readOffset int
}

func NewDecrypter(r io.Reader, key [32]byte) (*Decrypter, error) {

	block, err := aes.NewCipher(key[:])

	if err != nil {
		return nil, err
	}

	iv := [12]byte{}

	_, err = io.ReadFull(r, iv[:])

	if err != nil {
		return nil, err
	}

	return &Decrypter{
		r: bufio.NewReader(r),

		buf:        nil,
		readOffset: 0,

		iv:       iv,
		blockNum: 0,
		hasher:   hmac.New(sha256.New, key[:]),
		block:    block,
	}, nil
}

var ErrFailedDecryption error = errors.New("Failed to decrypt block")

func (d *Decrypter) Read(p []byte) (int, error) {
	// No block data left to read, need to read another block
	if d.readOffset == len(d.buf) {
		// Figure out how many cipher text bytes there are to read
		lenBuf := [4]byte{}
		_, err := io.ReadFull(d.r, lenBuf[:])

		if err != nil {
			return 0, err
		}

		dataSize := int(binary.LittleEndian.Uint32(lenBuf[:]))
		readSize := dataSize + 32

		// Make sure that internal buffer is large enough
		d.buf = slices.Grow(d.buf[:0], readSize)[:readSize]

		_, err = io.ReadFull(d.r, d.buf)

		if err != nil {
			return 0, err
		}

		iv := [16]byte{}
		copy(iv[:], d.iv[:])
		binary.LittleEndian.PutUint32(iv[12:], d.blockNum)

		d.block.Encrypt(iv[:], iv[:])

		// Extract out given data and HMAC
		data := d.buf[:dataSize]
		cipherHash := d.buf[dataSize:]

		d.hasher.Reset()
		d.hasher.Write(iv[:])
		d.hasher.Write(data)

		h := d.hasher.Sum(nil)

		// Verify HMAC
		if subtle.ConstantTimeCompare(h, cipherHash) == 0 {
			return 0, ErrFailedDecryption
		}

		cbc := cipher.NewCBCDecrypter(d.block, iv[:])

		// Decrypt the chunk
		cbc.CryptBlocks(data, data)

		// Unpad the PKCS data
		buf, err := PKCSUnpad(data)

		if err != nil {
			return 0, ErrFailedDecryption
		}

		// Zero out any remaining buffer information
		clear(buf[len(buf):cap(buf)])

		d.buf = buf
		d.readOffset = 0

		d.blockNum++
	}

	l := copy(p, d.buf[d.readOffset:])
	d.readOffset += l

	return l, nil
}
