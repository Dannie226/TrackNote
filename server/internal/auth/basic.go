package auth

import (
	"context"
	"crypto/rand"
	"crypto/subtle"
	"encoding/base64"
	"fmt"
	"strings"
	"time"

	"github.com/Dannie226/TrackNote/server/internal/email"
	"github.com/Dannie226/TrackNote/server/internal/keys"
	"github.com/Dannie226/TrackNote/server/internal/middleware"
	"github.com/Dannie226/TrackNote/server/internal/queries"
	"github.com/jackc/pgx/v5/pgtype"
	"golang.org/x/crypto/argon2"
)

type basicAuthenticator struct {
	s *keys.SelectingEncrypter
	m *keys.KeyManager
	c *email.EmailClient
}

const (
	Argon2Mem    uint32 = 19456
	Argon2Time   uint32 = 2
	Argon2Par    uint8  = 1
	Argon2KeyLen uint32 = 32
)

type BasicAuthInfo struct {
	Username string `json:"username"`
	Password string `json:"password"`

	// Not require for authentication, just creation
	Email string `json:"email"`
}

func NewBasicAuthenticator(s *keys.SelectingEncrypter, m *keys.KeyManager, c *email.EmailClient) Authenticator {
	a := &basicAuthenticator{
		s: s,
		m: m,
		c: c,
	}

	return a
}

func (a *basicAuthenticator) AuthenticateUser(ctx context.Context, q *queries.Queries, info any) (SessionInfo, error) {
	basicInfo, ok := info.(*BasicAuthInfo)

	if !ok {
		return SessionInfo{}, ErrIncorrectInfo
	}

	usernameHash := a.s.GetDataHash([]byte(basicInfo.Username))

	authInfo, err := q.GetBasicInfoByUsername(ctx, usernameHash)

	if err != nil {
		return SessionInfo{}, fmt.Errorf("Faile to get user auth info: %w", err)
	}

	if authInfo.VerifyString.Valid {
		return SessionInfo{}, ErrAuthenticationFailed
	}

	hash := argon2.IDKey([]byte(basicInfo.Password), authInfo.PasswordSalt, Argon2Time, Argon2Mem, Argon2Par, Argon2KeyLen)
	username, err := a.s.DecryptData(authInfo.Username, usernameHash)

	hashSame := subtle.ConstantTimeCompare(hash, authInfo.PasswordHash)
	userSame := subtle.ConstantTimeCompare(username, []byte(basicInfo.Username))

	if err != nil {
		return SessionInfo{}, fmt.Errorf("Failed to decrypt username: %w", err)
	}

	if hashSame == 0 {
		return SessionInfo{}, ErrAuthenticationFailed
	}

	if userSame == 0 {
		return SessionInfo{}, ErrAuthenticationFailed
	}

	s := SessionInfo{}
	s.UserID = authInfo.UserID

	err = setSessionID(ctx, q, &s)

	if err != nil {
		return SessionInfo{}, fmt.Errorf("Failed to set session info: %w", err)
	}

	return s, nil
}

func (a *basicAuthenticator) CreateUser(ctx context.Context, q *queries.Queries, info any) (SessionInfo, error) {
	basicInfo, ok := info.(*BasicAuthInfo)

	if !ok {
		return SessionInfo{}, ErrIncorrectInfo
	}

	usernameHash := a.s.GetDataHash([]byte(basicInfo.Username))

	hasInfo, err := q.HasBasicInfo(ctx, usernameHash)

	if err != nil {
		return SessionInfo{}, fmt.Errorf("Failed to check for basic info existence: %w", err)
	}

	if hasInfo {
		return SessionInfo{}, ErrAlreadyExists
	}

	email, emailHash := a.s.EncryptData([]byte(basicInfo.Email))

	userId, err := q.CreateUser(ctx, emailHash, email)

	if err != nil {
		return SessionInfo{}, fmt.Errorf("Failed to create new user: %w", err)
	}

	_, err = a.m.GetSelectingEncryptor(ctx, fmt.Sprintf("user_%d", userId))

	if err != nil {
		return SessionInfo{}, fmt.Errorf("Failed to create selector for user: %w", err)
	}

	username, usernameHash := a.s.EncryptData([]byte(basicInfo.Username))
	passSalt := [16]byte{}

	rand.Read(passSalt[:])

	passHash := argon2.IDKey([]byte(basicInfo.Password), passSalt[:], Argon2Time, Argon2Mem, Argon2Par, Argon2KeyLen)

	nonce := [256]byte{}
	rand.Read(nonce[:])

	verString := base64.RawURLEncoding.EncodeToString(nonce[:])

	err = q.CreateBasicInfo(ctx, queries.CreateBasicInfoParams{
		UserID:       userId,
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
		return SessionInfo{}, fmt.Errorf("Failed to insert basic auth info into database: %w", err)
	}

	b := strings.Builder{}

	fmt.Fprintf(&b, `You are recieving this email because an account with TrackNote was registered using this email.
If you did not register with us, please disregard the email.
If you did register with us, please click the following link.
<a href="https://tracknoteapp.com/account/create/basic/page?verification_id=%s">https://tracknoteapp.com/account/create/basic/page?verification_id=%s</a>`,
		verString, verString,
	)

	err = a.c.SendEmail(b.String(), basicInfo.Email)

	if err != nil {
		return SessionInfo{}, fmt.Errorf("Failed to send verification email: %w", err)
	}

	pool := middleware.GetPool(ctx)

	time.AfterFunc(35*time.Minute, func() {
		queries.New(pool).DeleteIfExpired(context.Background(), userId)
	})

	s := SessionInfo{}
	s.UserID = userId

	return s, nil
}
