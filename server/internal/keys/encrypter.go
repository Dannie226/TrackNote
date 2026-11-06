package keys

import (
	"crypto"
	"crypto/aes"
	"crypto/cipher"
	"crypto/hmac"
	_ "crypto/sha512"
	"fmt"
)

type SelectingEncrypter struct {
	hasher  crypto.Hash
	hashKey []byte
	cipher  cipher.AEAD
}

// Creates a new [SelectingEncrypter] using the
// given keys
func NewSelectingEncrypter(encKey []byte, hashKey []byte) (*SelectingEncrypter, error) {
	block, err := aes.NewCipher(encKey)

	if err != nil {
		return nil, fmt.Errorf("Failed to create encryption cipher: %w", err)
	}

	c, err := cipher.NewGCMWithRandomNonce(block)

	if err != nil {
		return nil, fmt.Errorf("Failed to create encryption cipher: %w", err)
	}

	return &SelectingEncrypter{
		hasher:  crypto.SHA512,
		cipher:  c,
		hashKey: hashKey,
	}, nil
}

// Gets the hash for the given data for lookups in a database
func (s *SelectingEncrypter) GetDataHash(data []byte) []byte {
	h := hmac.New(s.hasher.New, s.hashKey)

	h.Write(data)

	return h.Sum(nil)
}

// Encrypts the data and returns a hash for db uniqueness
// If this method is used, the data hash *must* be passed
// into [SelectingEncrypter.DecryptData] as the dataHash parameter
// The second return value will be exactly the same as a
// call to [SelectingEncrypter.GetDataHash]
func (s *SelectingEncrypter) EncryptData(data []byte) ([]byte, []byte) {
	dataHash := s.GetDataHash(data)
	encData := s.cipher.Seal(nil, nil, data, dataHash)

	return encData, dataHash
}

// Encrypts the raw data as is
func (s *SelectingEncrypter) EncryptRawData(data []byte) []byte {
	return s.cipher.Seal(nil, nil, data, nil)
}

// If decrypting an output from [SelectingEncrypter.EncryptRawData]
// data hash should be nil, otherwise it should be the second output
// from [SelectingEncrypter.EncryptData]
func (s *SelectingEncrypter) DecryptData(data, dataHash []byte) ([]byte, error) {
	return s.cipher.Open(nil, nil, data, dataHash)
}
