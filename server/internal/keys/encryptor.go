package keys

import (
	"crypto"
	"crypto/aes"
	"crypto/cipher"
	"crypto/hmac"
	_ "crypto/sha512"
	"fmt"
)

type SelectingEncryptor struct {
	hasher  crypto.Hash
	hashKey []byte
	cipher  cipher.AEAD
}

func NewSelectingEncryptor(encKey []byte, hashKey []byte) (*SelectingEncryptor, error) {
	block, err := aes.NewCipher(encKey)

	if err != nil {
		return nil, fmt.Errorf("Failed to create encryption cipher: %w", err)
	}

	c, err := cipher.NewGCMWithRandomNonce(block)

	if err != nil {
		return nil, fmt.Errorf("Failed to create encryption cipher: %w", err)
	}

	return &SelectingEncryptor{
		hasher:  crypto.SHA512,
		cipher:  c,
		hashKey: hashKey,
	}, nil
}

func (s *SelectingEncryptor) GetDataHash(data []byte) []byte {
	h := hmac.New(s.hasher.New, s.hashKey)

	h.Write(data)

	return h.Sum(nil)
}

func (s *SelectingEncryptor) EncryptData(data []byte) ([]byte, []byte) {
	dataHash := s.GetDataHash(data)
	encData := s.cipher.Seal(nil, nil, data, dataHash)

	return encData, dataHash
}

func (s *SelectingEncryptor) DecryptData(data, dataHash []byte) ([]byte, error) {
	return s.cipher.Open(nil, nil, data, dataHash)
}
