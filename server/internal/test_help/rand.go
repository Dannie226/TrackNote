package testhelp

import (
	"crypto/sha256"
	"encoding/binary"
	"io"
	"math/bits"
	"sync/atomic"
)

// A ChaCha cipher that runs as a CSPRNG
// Safe for concurrent use
// DO NOT USE THIS AS A STREAM CIPHER
// It throws away data in blocks to allow
// for easier concurrent use (i.e. if you ask
// for 1 random byte, it will generate 64, then
// throw away 63)
// This is also only intended to be used during
// testing to allow for a full CSPRNG while still
// being able to seed it for testing, however
// it is a full strength CSPRNG, so it will work
// for non-test cases so long as the key is strong
type chacha struct {
	key     [8]uint32
	counter atomic.Uint64
	rounds  uint8
}

// The constant first 4 words of the ChaCha20 state.
const (
	j0 uint32 = 0x61707865 // expa
	j1 uint32 = 0x3320646e // nd 3
	j2 uint32 = 0x79622d32 // 2-by
	j3 uint32 = 0x6b206574 // te k
)

func quarterRound(a, b, c, d uint32) (uint32, uint32, uint32, uint32) {
	a += b
	d ^= a
	d = bits.RotateLeft32(d, 16)
	c += d
	b ^= c
	b = bits.RotateLeft32(b, 12)
	a += b
	d ^= a
	d = bits.RotateLeft32(d, 8)
	c += d
	b ^= c
	b = bits.RotateLeft32(b, 7)

	return a, b, c, d
}

func (c *chacha) runBlock(ctr uint64, out []byte) {
	// Pre-run length check
	_ = out[63]

	ctr0 := uint32((ctr >> 0x00) & 0xFFFFFFFF)
	ctr1 := uint32((ctr >> 0x20) & 0xFFFFFFFF)

	initial := [16]uint32{
		j0, j1, j2, j3,
		c.key[0], c.key[1], c.key[2], c.key[3],
		c.key[4], c.key[5], c.key[6], c.key[7],
		ctr0, ctr1, 0, 0,
	}

	x := [16]uint32{}

	copy(x[:], initial[:])

	// Consider hard coding a count here to allow
	// Go to fully unroll the loop
	// Might not be necessary as c.rounds isn't
	// intended to be secret and this is only
	// supposed to be used in testing anyway
	for i := uint8(0); i < c.rounds; i++ {
		x[0], x[4], x[8], x[12] = quarterRound(x[0], x[4], x[8], x[12])
		x[1], x[5], x[9], x[13] = quarterRound(x[1], x[5], x[9], x[13])
		x[2], x[6], x[10], x[14] = quarterRound(x[2], x[6], x[10], x[14])
		x[3], x[7], x[11], x[15] = quarterRound(x[3], x[7], x[11], x[15])

		x[0], x[5], x[10], x[15] = quarterRound(x[0], x[5], x[10], x[15])
		x[1], x[6], x[11], x[12] = quarterRound(x[1], x[6], x[11], x[12])
		x[2], x[7], x[8], x[13] = quarterRound(x[2], x[7], x[8], x[13])
		x[3], x[4], x[9], x[14] = quarterRound(x[3], x[4], x[9], x[14])
	}

	for i := range x {
		x[i] += initial[i]
	}

	binary.LittleEndian.PutUint32(out[0:4], x[0])
	binary.LittleEndian.PutUint32(out[4:8], x[1])
	binary.LittleEndian.PutUint32(out[8:12], x[2])
	binary.LittleEndian.PutUint32(out[12:16], x[3])
	binary.LittleEndian.PutUint32(out[16:20], x[4])
	binary.LittleEndian.PutUint32(out[20:24], x[5])
	binary.LittleEndian.PutUint32(out[24:28], x[6])
	binary.LittleEndian.PutUint32(out[28:32], x[7])
	binary.LittleEndian.PutUint32(out[32:36], x[8])
	binary.LittleEndian.PutUint32(out[36:40], x[9])
	binary.LittleEndian.PutUint32(out[40:44], x[10])
	binary.LittleEndian.PutUint32(out[44:48], x[11])
	binary.LittleEndian.PutUint32(out[48:52], x[12])
	binary.LittleEndian.PutUint32(out[52:56], x[13])
	binary.LittleEndian.PutUint32(out[56:60], x[14])
	binary.LittleEndian.PutUint32(out[60:64], x[15])
}

func (c *chacha) Read(p []byte) (int, error) {
	r := len(p)

	if r == 0 {
		return 0, nil
	}

	blockCount := uint64((r + 63) / 64)

	ctr := c.counter.Add(blockCount) - blockCount

	buf := [64]byte{}

	for len(p) > 0 {
		c.runBlock(ctr, buf[:])
		l := copy(p, buf[:])
		p = p[l:]
		ctr++
	}

	return r, nil
}

// Creates a new CSPRNG with the given key as it's seed
// Uses ChaCha20 as its underlying stream cipher
func NewCSPRNG(key [32]byte) io.Reader {
	return &chacha{
		key: [8]uint32{
			binary.LittleEndian.Uint32(key[0:4]),
			binary.LittleEndian.Uint32(key[4:8]),
			binary.LittleEndian.Uint32(key[8:12]),
			binary.LittleEndian.Uint32(key[12:16]),
			binary.LittleEndian.Uint32(key[16:20]),
			binary.LittleEndian.Uint32(key[20:24]),
			binary.LittleEndian.Uint32(key[24:28]),
			binary.LittleEndian.Uint32(key[28:32]),
		},
		counter: atomic.Uint64{},
		rounds:  10,
	}
}

// Creates a new CSPRNG with the given key as it's seed
// Uses ChaCha20 as its underlying stream cipher
// This is used for testing my implementation of ChaCha20
// Yes... testing the thing to help with tests...
func NewCSPRNGWithCounter(key [32]byte, ctr uint64) io.Reader {
	c := &chacha{
		key: [8]uint32{
			binary.LittleEndian.Uint32(key[0:4]),
			binary.LittleEndian.Uint32(key[4:8]),
			binary.LittleEndian.Uint32(key[8:12]),
			binary.LittleEndian.Uint32(key[12:16]),
			binary.LittleEndian.Uint32(key[16:20]),
			binary.LittleEndian.Uint32(key[20:24]),
			binary.LittleEndian.Uint32(key[24:28]),
			binary.LittleEndian.Uint32(key[28:32]),
		},
		counter: atomic.Uint64{},
		rounds:  10,
	}

	c.counter.Store(ctr)
	return c
}

func GetTestKey(extraSeed uint64) [32]byte {
	// Hello + seed
	a := [32]byte{}
	d := a[:0]

	// Text is 24 characters long
	d = append(d, "Super Secret Testing Key"...)

	d = binary.LittleEndian.AppendUint64(d, extraSeed)
	return sha256.Sum256(d)
}
