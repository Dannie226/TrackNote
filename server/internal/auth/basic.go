package auth

import (
	"context"
	"crypto/rand"
	"crypto/subtle"
	"encoding/base64"
	"fmt"
	"time"

	"github.com/Dannie226/TrackNote/server/internal/keys"
	"github.com/Dannie226/TrackNote/server/internal/queries"
	"github.com/jackc/pgx/v5/pgtype"
	"golang.org/x/crypto/argon2"
)

type basicAuthenticator struct {
	s *keys.SelectingEncryptor
	m *keys.KeyManager
}

const (
	Argon2Mem    uint32 = 19456
	Argon2Time   uint32 = 2
	Argon2Par    uint8  = 1
	Argon2KeyLen uint32 = 32
)

type BasicAuthInfo struct {
	Username string
	Password string

	// Not required for authentication, just creation
	Email string
}

func NewBasicAuthenticator(s *keys.SelectingEncryptor, m *keys.KeyManager) Authenticator {
	a := &basicAuthenticator{
		s: s,
		m: m,
	}

	return a
}

func (a *basicAuthenticator) AuthenticateUser(ctx context.Context, q *queries.Queries, info any) (int64, error) {
	basicInfo, ok := info.(*BasicAuthInfo)

	if !ok {
		return 0, ErrIncorrectInfo
	}

	usernameHash := a.s.GetDataHash([]byte(basicInfo.Username))

	authInfo, err := q.GetBasicInfoByUsername(ctx, usernameHash)

	if err != nil {
		return 0, fmt.Errorf("Failed to get user auth info: %w", err)
	}

	if authInfo.VerifyString.Valid {
		return 0, ErrAuthenticationFailed
	}

	hash := argon2.IDKey([]byte(basicInfo.Password), authInfo.PasswordSalt, Argon2Time, Argon2Mem, Argon2Par, Argon2KeyLen)
	username, err := a.s.DecryptData(authInfo.Username, usernameHash)

	hashSame := subtle.ConstantTimeCompare(hash, authInfo.PasswordHash)
	userSame := subtle.ConstantTimeCompare(username, []byte(basicInfo.Username))

	if err != nil {
		return 0, fmt.Errorf("Failed to decrypt username: %w", err)
	}

	if hashSame == 0 {
		return 0, ErrAuthenticationFailed
	}

	if userSame == 0 {
		return 0, ErrAuthenticationFailed
	}

	return authInfo.UserID, nil
}

func (a *basicAuthenticator) CreateUser(ctx context.Context, q *queries.Queries, info any) (int64, error) {
	basicInfo, ok := info.(*BasicAuthInfo)

	if !ok {
		return 0, ErrIncorrectInfo
	}

	usernameHash := a.s.GetDataHash([]byte(basicInfo.Username))

	hasInfo, err := q.HasBasicInfo(ctx, usernameHash)

	if err != nil {
		return 0, fmt.Errorf("Failed to check for basic info existence: %w", err)
	}

	if hasInfo {
		return 0, ErrAlreadyExists
	}

	keyName := base64.RawStdEncoding.EncodeToString(usernameHash) + "_enc_key"

	id, err := a.m.CreateKey(ctx, q, keyName, keys.Encryption)

	if err != nil {
		return 0, fmt.Errorf("Failed to create encryption key for user: %w", err)
	}

	userId, err := q.CreateUser(ctx, id)

	if err != nil {
		return 0, fmt.Errorf("Failed to create new user: %w", err)
	}

	email, emailHash := a.s.EncryptData([]byte(basicInfo.Email))
	username, usernameHash := a.s.EncryptData([]byte(basicInfo.Username))
	passSalt := [16]byte{}

	rand.Read(passSalt[:])

	passHash := argon2.IDKey([]byte(basicInfo.Password), passSalt[:], Argon2Time, Argon2Mem, Argon2Par, Argon2KeyLen)

	nonce := [256]byte{}
	rand.Read(nonce[:])

	verString := base64.RawURLEncoding.EncodeToString(nonce[:])

	err = q.CreateBasicInfo(ctx, queries.CreateBasicInfoParams{
		UserID:       userId,
		EmailHash:    emailHash,
		Email:        email,
		UsernameHash: usernameHash,
		Username:     username,
		PasswordSalt: passSalt[:],
		PasswordHash: passHash,
		VerifyString: pgtype.Text{
			String: verString,
			Valid:  true,
		},
		VerifyExpiry: pgtype.Timestamptz{
			Time:  time.Now().Add(30 * time.Minute),
			Valid: true,
		},
	})

	if err != nil {
		return 0, fmt.Errorf("Failed to insert basic auth info into database: %w", err)
	}

	return userId, nil
}
