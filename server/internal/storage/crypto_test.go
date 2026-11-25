package storage_test

import (
	"bytes"
	"crypto/sha256"
	"io"
	"slices"
	"testing"

	"github.com/Dannie226/TrackNote/server/internal/storage"
	testhelp "github.com/Dannie226/TrackNote/server/internal/test_help"
	"github.com/stretchr/testify/require"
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
	require := require.New(t)
	buf := bytes.NewBuffer(nil)

	enc, dec, err := setup(buf, buf)
	require.Nil(err, "Failed to set up encrypt/decrypt")

	_, err = enc.Write([]byte("Hello World!"))
	require.Nil(err, "Failed to write into encrypter")

	err = enc.Close()
	require.Nil(err, "Failed to close encrypter")

	decInfo, err := io.ReadAll(dec)
	require.Nil(err, "Failed to read info from decrypter")

	require.Equalf(string(decInfo), "Hello World!", "Encryption or decryption failed: Expected \"Hello World!\" got \"%s\"", string(decInfo))
}

func TestPseudoRandomSmall(t *testing.T) {
	require := require.New(t)
	buf := bytes.NewBuffer(nil)

	enc, dec, err := setup(buf, buf)
	require.Nil(err, "Failed to set up encrypt/decrypt")

	rng := testhelp.NewCSPRNG(testhelp.GetTestKey(10))

	infoBuf := bytes.NewBuffer(nil)

	_, err = io.CopyN(io.MultiWriter(infoBuf, enc), rng, 16)
	require.Nil(err, "Failed to write into encrypter")

	err = enc.Close()
	require.Nil(err, "Failed to close encrypter")

	decInfo, err := io.ReadAll(dec)
	require.Nil(err, "Failed to read info from decrypter")

	require.True(slices.Equal(infoBuf.Bytes(), decInfo), "Encryption or decryption failed")
}

func TestPseudoRandomMedium(t *testing.T) {
	require := require.New(t)
	buf := bytes.NewBuffer(nil)

	enc, dec, err := setup(buf, buf)
	require.Nil(err, "Failed to set up encrypt/decrypt")

	rng := testhelp.NewCSPRNG(testhelp.GetTestKey(10))

	infoBuf := bytes.NewBuffer(nil)

	_, err = io.CopyN(io.MultiWriter(infoBuf, enc), rng, 4096)
	require.Nil(err, "Failed to write into encrypter")

	err = enc.Close()
	require.Nil(err, "Failed to close encrypter")

	decInfo, err := io.ReadAll(dec)
	require.Nil(err, "Failed to read info from decrypter")

	require.True(slices.Equal(infoBuf.Bytes(), decInfo), "Encryption or decryption failed")
}

func TestPseudoRandomHuge(t *testing.T) {
	require := require.New(t)
	buf := bytes.NewBuffer(nil)

	enc, dec, err := setup(buf, buf)
	require.Nil(err, "Failed to set up encrypt/decrypt")

	rng := testhelp.NewCSPRNG(testhelp.GetTestKey(10))

	infoBuf := bytes.NewBuffer(nil)

	_, err = io.CopyN(io.MultiWriter(infoBuf, enc), rng, 32*storage.MB)
	require.Nil(err, "Failed to write into encrypter")

	err = enc.Close()
	require.Nil(err, "Failed to close encrypter")

	decInfo, err := io.ReadAll(dec)
	require.Nil(err, "Failed to read info from decrypter")

	require.True(slices.Equal(infoBuf.Bytes(), decInfo), "Encryption or decryption failed")
}

func TestDecryptionFail(t *testing.T) {
	require := require.New(t)
	buf := bytes.NewBuffer(nil)

	enc, dec, err := setup(buf, buf)
	require.Nil(err, "Failed to set up encrypt/decrypt")

	rng := testhelp.NewCSPRNG(testhelp.GetTestKey(10))

	infoBuf := bytes.NewBuffer(nil)

	_, err = io.CopyN(io.MultiWriter(infoBuf, enc), rng, 32*storage.MB)
	require.Nil(err, "Failed to write into encrypter")

	err = enc.Close()
	require.Nil(err, "Failed to close encrypter")

	// Change a piece of data
	buf.Bytes()[5]++

	decInfo, err := io.ReadAll(dec)

	require.NotNil(err, "Decryption should have failed")
	require.Equal(len(decInfo), 0, "Decryption failure should read nothing")
}
