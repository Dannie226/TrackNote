package testhelp

import (
	"context"
	"crypto/rand"
	"fmt"

	"github.com/Dannie226/TrackNote/server/internal/auth"
	"github.com/Dannie226/TrackNote/server/internal/keys"
	"github.com/Dannie226/TrackNote/server/internal/queries"
	"github.com/Dannie226/TrackNote/server/internal/session"
	"github.com/jackc/pgx/v5/pgtype"
	"golang.org/x/crypto/argon2"
)

type UserCreator struct {
	s *keys.SelectingEncrypter
	m *keys.KeyManager
}

const (
	Argon2Mem    uint32 = 19456
	Argon2Time   uint32 = 2
	Argon2Par    uint8  = 1
	Argon2KeyLen uint32 = 32
)

func NewUserCreator(s *keys.SelectingEncrypter, m *keys.KeyManager) *UserCreator {
	a := &UserCreator{
		s: s,
		m: m,
	}

	return a
}

func (a *UserCreator) CreateUser(ctx context.Context, q *queries.Queries, userName, password, emailAddr string) (session.SessionInfo, error) {
	usernameHash := a.s.GetDataHash([]byte(userName))

	hasInfo, err := q.HasBasicInfo(ctx, usernameHash)

	if err != nil {
		return session.SessionInfo{}, fmt.Errorf("Failed to check for basic info existence: %w", err)
	}

	if hasInfo {
		return session.SessionInfo{}, auth.ErrAlreadyExists
	}

	email, emailHash := a.s.EncryptData([]byte(emailAddr))

	userId, err := q.CreateUser(ctx, emailHash, email)

	if err != nil {
		return session.SessionInfo{}, fmt.Errorf("Failed to create new user: %w", err)
	}

	_, err = a.m.GetSelectingEncrypter(ctx, fmt.Sprintf("user_%d", userId))

	if err != nil {
		return session.SessionInfo{}, fmt.Errorf("Failed to create selector for user: %w", err)
	}

	username, usernameHash := a.s.EncryptData([]byte(userName))
	passSalt := [16]byte{}

	rand.Read(passSalt[:])

	passHash := argon2.IDKey([]byte(password), passSalt[:], Argon2Time, Argon2Mem, Argon2Par, Argon2KeyLen)

	err = q.CreateBasicInfo(ctx, queries.CreateBasicInfoParams{
		UserID:       userId,
		UsernameHash: usernameHash,
		Username:     username,
		PasswordSalt: passSalt[:],
		PasswordHash: passHash,
		VerifyString: pgtype.Text{
			Valid: false,
		},
		VerifyExpiry: pgtype.Timestamptz{
			Valid: false,
		},
	})

	s := session.SessionInfo{}
	s.UserID = userId

	return s, nil
}
