package main

import (
	"bytes"
	"crypto/sha256"

	"github.com/aws/aws-sdk-go-v2/aws"
)

func LoadKEK(awsCfg aws.Config) ([]byte, error) {
	kek := sha256.Sum256([]byte("Hello"))
	return bytes.Clone(kek[:]), nil

	/*
		cipher, err := os.ReadFile("./.secrets/kek.bin")

		if err != nil {
			return nil, err
		}

		c := kms.NewFromConfig(awsCfg)

		output, err := c.Decrypt(context.Background(), &kms.DecryptInput{
			KeyId: aws.String("arn:aws:kms:us-east-2:772097700143:key/ae05a3e7-854e-4f3a-8fba-80fe5ef2219e"),
			EncryptionContext: map[string]string{
				"key_type": "application_kek",
			},
			CiphertextBlob: cipher,
		})

		if err != nil {
			return nil, err
		}

		return output.Plaintext, nil
	*/
}
