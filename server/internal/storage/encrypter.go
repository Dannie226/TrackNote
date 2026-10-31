package storage

import (
	"crypto/aes"
	"crypto/cipher"
	"crypto/hmac"
	"crypto/sha256"
	"encoding/binary"
	"hash"
	"io"
)

type Encrypter struct {
	w        io.Writer
	buf      []byte
	iv       [12]byte
	len      int
	blockNum uint32
	block    cipher.Block
	hasher   hash.Hash
}

// Creates an [io.WriteCloser] that encrypts data using AES-CBC with some
// small modifications to how the IV is generated.
// This does chunked encoding of the data meaning that the actual output
// is written in blocks that all have their own IV and HMAC for authentication.
// The given IV is used to generate the IV for each block
// This quite nicely allows for streaming the encrypting and decrypting of
// the actual message
func NewEncrypter(w io.Writer, key [32]byte, iv [12]byte) (*Encrypter, error) {
	buf := make([]byte, 2*1024*1024)

	block, err := aes.NewCipher(key[:])

	if err != nil {
		return nil, err
	}

	_, err = w.Write(iv[:])

	if err != nil {
		return nil, err
	}

	return &Encrypter{
		buf:      buf,
		iv:       iv,
		w:        w,
		len:      0,
		blockNum: 0,
		hasher:   hmac.New(sha256.New, key[:]),
		block:    block,
	}, nil
}

func (e *Encrypter) processBuf() error {
	if e.len == 0 {
		return nil
	}

	// Possibly consider randomly generating the IV
	// using crypto/rand and then sending the IV along
	// side the cipher text. IV Space is probably large
	// enough to not care about collisions
	// For now though, this seems like a good way to combine
	// the key, the block number, and some randomness

	// I am not worrying about the block count overflowing.
	// With the way that this is programmed, blocks are 2MB large,
	// and there can be ~4B blocks meaning that the max file size is
	// 8PB... I will probably limit file size well before reaching
	// that limit

	iv := [16]byte{}
	copy(iv[:], e.iv[:])
	binary.LittleEndian.PutUint32(iv[12:], e.blockNum)
	e.block.Encrypt(iv[:], iv[:])

	cipherLen := PKCSPadLength(e.len)

	// 4 bytes for cipher text length
	// cipher text with PKCS padding
	// 32 bytes for HMAC
	out := make([]byte, 4+cipherLen, 4+cipherLen+32)
	binary.LittleEndian.PutUint32(out, uint32(cipherLen))

	cbc := cipher.NewCBCEncrypter(e.block, iv[:])

	out = PKCSAppend(out[:4], e.buf[:e.len])

	cbc.CryptBlocks(out[4:], out[4:])

	// Compute HMAC
	// Run the HMAC over the encrypted data because that is
	// generally better, plus the IV needs to be authenticated
	e.hasher.Reset()
	e.hasher.Write(iv[:])
	e.hasher.Write(out[4:])

	out = e.hasher.Sum(out)

	e.blockNum++
	e.len = 0

	_, err := e.w.Write(out)

	return err
}

func (e *Encrypter) Write(p []byte) (int, error) {
	written := 0

	// Write requires that all of the given buffer is
	// written for there to be no error, so I need to
	// write it in chunks
	for len(p) > 0 {
		// Because writing happens in chunks, I need
		// to fill up the current chunk before writing
		// out the chunk

		if len(p) < len(e.buf[e.len:]) {
			copy(e.buf[e.len:], p)
			e.len += len(p)
			written += len(p)
			return written, nil
		}

		// Figure out how much data to write in
		// the current chunk
		toWrite := len(e.buf) - e.len

		// Copy takes the lesser of the two lengths
		// meaning that toWrite does match how many
		// bytes are copied into the buffer
		copy(e.buf[e.len:], p)

		// Fills buffer, so need to reset the length
		e.len = len(e.buf)

		// Does the actual encryption and chunk writing
		err := e.processBuf()

		// If there was an error during writing, report
		// that and tell how many bytes were successfully
		// written from the given buffer
		// Note: This is not supposed to return how many
		// bytes were successfully written to the underlying
		// writer, just how many bytes from the given buffer
		// were successfully processed
		if err != nil {
			return written, err
		}

		written += toWrite
		p = p[toWrite:]
	}

	return written, nil
}

func (e *Encrypter) Close() error {
	// Process the remaining buffer data
	// and output the encrypted data
	return e.processBuf()
}
