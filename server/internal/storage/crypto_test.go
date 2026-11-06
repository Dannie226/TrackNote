package storage_test

import (
	"bytes"
	"crypto/sha256"
	"io"
	mrand "math/rand"
	"slices"
	"testing"

	"github.com/Dannie226/TrackNote/server/internal/storage"
)

func setup(encOutput io.Writer, encInput io.Reader) (*storage.Encrypter, *storage.Decrypter, error) {
	hash := sha256.New()
	sumBuf := [32]byte{}

	key := [32]byte{}

	hash.Write([]byte("Some very secret string"))
	hash.Sum(sumBuf[:0])

	copy(key[:], sumBuf[:])

	iv := [12]byte{}

	hash.Reset()
	hash.Write([]byte("Fun initialization string"))
	hash.Sum(sumBuf[:0])

	copy(iv[:], sumBuf[:])

	enc, err := storage.NewEncrypter(encOutput, key, iv)

	if err != nil {
		return nil, nil, err
	}

	dec, err := storage.NewDecrypter(encInput, key, iv)

	if err != nil {
		return nil, nil, err
	}

	return enc, dec, nil
}

func TestBasic(t *testing.T) {
	buf := bytes.NewBuffer(nil)

	enc, dec, err := setup(buf, buf)

	if err != nil {
		t.Errorf("Got error during setup: %v\n", err)
		return
	}

	_, err = enc.Write([]byte("Hello World!"))

	if err != nil {
		t.Errorf("Failed to write into encryptor: %v\n", err)
		return
	}

	err = enc.Close()

	if err != nil {
		t.Errorf("Failed to close encryptor: %v\n", err)
		return
	}

	decInfo, err := io.ReadAll(dec)

	if err != nil {
		t.Errorf("Failed to read information from decryptor: %v\n", err)
		return
	}

	if string(decInfo) != "Hello World!" {
		t.Errorf("Full encryption/decryption failed: Expected \"Hello World\" got \"%s\"\n", string(decInfo))
		return
	}
}

func TestPseudoRandomSmall(t *testing.T) {
	buf := bytes.NewBuffer(nil)

	enc, dec, err := setup(buf, buf)

	if err != nil {
		t.Errorf("Got error during setup: %v\n", err)
		return
	}

	s := mrand.NewSource(10)
	rng := mrand.New(s)

	infoBuf := bytes.NewBuffer(nil)

	_, err = io.CopyN(io.MultiWriter(infoBuf, enc), rng, 16)

	if err != nil {
		t.Errorf("Failed to write pseudo random information into encryptor: %v\n", err)
		return
	}

	err = enc.Close()

	if err != nil {
		t.Errorf("Failed to close encryptor: %v\n", err)
		return
	}

	decInfo, err := io.ReadAll(dec)

	if err != nil {
		t.Errorf("Failed to read information from decryptor: %v\n", err)
		return
	}

	if !slices.Equal(infoBuf.Bytes(), decInfo) {
		t.Errorf("Full pseudorandom encryption/decryption failed: Expected %v, got %v", infoBuf.Bytes(), decInfo)
		return
	}
}

func TestPseudoRandomMedium(t *testing.T) {
	buf := bytes.NewBuffer(nil)

	enc, dec, err := setup(buf, buf)

	if err != nil {
		t.Errorf("Got error during setup: %v\n", err)
		return
	}

	s := mrand.NewSource(10)
	rng := mrand.New(s)

	infoBuf := bytes.NewBuffer(nil)

	_, err = io.CopyN(io.MultiWriter(infoBuf, enc), rng, 4096)

	if err != nil {
		t.Errorf("Failed to write pseudo random information into encryptor: %v\n", err)
		return
	}

	err = enc.Close()

	if err != nil {
		t.Errorf("Failed to close encryptor: %v\n", err)
		return
	}

	decInfo, err := io.ReadAll(dec)

	if err != nil {
		t.Errorf("Failed to read information from decryptor: %v\n", err)
		return
	}

	if !slices.Equal(infoBuf.Bytes(), decInfo) {
		t.Errorf("Full pseudorandom encryption/decryption failed")
		return
	}
}

func TestPseudoRandomHuge(t *testing.T) {
	buf := bytes.NewBuffer(nil)

	enc, dec, err := setup(buf, buf)

	if err != nil {
		t.Errorf("Got error during setup: %v\n", err)
		return
	}

	s := mrand.NewSource(10)
	rng := mrand.New(s)

	infoBuf := bytes.NewBuffer(nil)

	// Hits multiple chunks
	_, err = io.CopyN(io.MultiWriter(infoBuf, enc), rng, 32*1024*1024)

	if err != nil {
		t.Errorf("Failed to write pseudo random information into encryptor: %v\n", err)
		return
	}

	err = enc.Close()

	if err != nil {
		t.Errorf("Failed to close encryptor: %v\n", err)
		return
	}

	decInfo, err := io.ReadAll(dec)

	if err != nil {
		t.Errorf("Failed to read information from decryptor: %v\n", err)
		return
	}

	if !slices.Equal(infoBuf.Bytes(), decInfo) {
		t.Errorf("Full pseudorandom encryption/decryption failed")
		return
	}
}

func TestDecryptionFail(t *testing.T) {
	buf := bytes.NewBuffer(nil)

	enc, dec, err := setup(buf, buf)

	if err != nil {
		t.Errorf("Got error during setup: %v\n", err)
		return
	}

	s := mrand.NewSource(10)
	rng := mrand.New(s)

	infoBuf := bytes.NewBuffer(nil)

	_, err = io.CopyN(io.MultiWriter(infoBuf, enc), rng, 16)

	if err != nil {
		t.Errorf("Failed to write pseudo random information into encryptor: %v\n", err)
		return
	}

	err = enc.Close()

	if err != nil {
		t.Errorf("Failed to close encryptor: %v\n", err)
		return
	}

	// Change a piece of data
	buf.Bytes()[5]++

	decInfo, err := io.ReadAll(dec)

	if err == nil {
		t.Errorf("Decryption should have failed\n")
		return
	}

	if len(decInfo) != 0 {
		t.Errorf("Decryption failure should read nothing out")
		return
	}
}
