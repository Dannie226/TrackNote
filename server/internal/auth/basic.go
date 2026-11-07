package auth

import (
	"context"
	"crypto/rand"
	"crypto/subtle"
	"encoding/base64"
	"encoding/json/v2"
	"fmt"
	"io"
	"net/http"
	"time"

	"github.com/Dannie226/TrackNote/server/internal/email"
	"github.com/Dannie226/TrackNote/server/internal/keys"
	"github.com/Dannie226/TrackNote/server/internal/middleware"
	"github.com/Dannie226/TrackNote/server/internal/queries"
	"github.com/Dannie226/TrackNote/server/internal/session"
	"github.com/aws/aws-sdk-go-v2/service/ses"
	"github.com/jackc/pgx/v5/pgtype"
	"golang.org/x/crypto/argon2"
)

type BasicAuthenticator struct {
	s *keys.SelectingEncrypter
	m *keys.KeyManager
	c *ses.Client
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

func NewBasicAuthenticator(s *keys.SelectingEncrypter, m *keys.KeyManager, c *ses.Client) *BasicAuthenticator {
	a := &BasicAuthenticator{
		s: s,
		m: m,
		c: c,
	}

	return a
}

func (a *BasicAuthenticator) AuthenticateUser(ctx context.Context, q *queries.Queries, info any) (session.SessionInfo, error) {
	basicInfo, ok := info.(*BasicAuthInfo)

	if !ok {
		return session.SessionInfo{}, ErrIncorrectInfo
	}

	usernameHash := a.s.GetDataHash([]byte(basicInfo.Username))

	authInfo, err := q.GetBasicInfoByUsername(ctx, usernameHash)

	if err != nil {
		return session.SessionInfo{}, fmt.Errorf("Faile to get user auth info: %w", err)
	}

	if authInfo.VerifyString.Valid {
		return session.SessionInfo{}, ErrAuthenticationFailed
	}

	hash := argon2.IDKey([]byte(basicInfo.Password), authInfo.PasswordSalt, Argon2Time, Argon2Mem, Argon2Par, Argon2KeyLen)
	username, err := a.s.DecryptData(authInfo.Username, usernameHash)

	hashSame := subtle.ConstantTimeCompare(hash, authInfo.PasswordHash)
	userSame := subtle.ConstantTimeCompare(username, []byte(basicInfo.Username))

	if err != nil {
		return session.SessionInfo{}, fmt.Errorf("Failed to decrypt username: %w", err)
	}

	if hashSame == 0 {
		return session.SessionInfo{}, ErrAuthenticationFailed
	}

	if userSame == 0 {
		return session.SessionInfo{}, ErrAuthenticationFailed
	}

	s := session.SessionInfo{}
	s.UserID = authInfo.UserID

	err = session.SetSessionID(ctx, q, &s)

	if err != nil {
		return session.SessionInfo{}, fmt.Errorf("Failed to set session info: %w", err)
	}

	return s, nil
}

func (a *BasicAuthenticator) CreateUser(ctx context.Context, q *queries.Queries, info any) (session.SessionInfo, error) {
	basicInfo, ok := info.(*BasicAuthInfo)

	if !ok {
		return session.SessionInfo{}, ErrIncorrectInfo
	}

	usernameHash := a.s.GetDataHash([]byte(basicInfo.Username))

	hasInfo, err := q.HasBasicInfo(ctx, usernameHash)

	if err != nil {
		return session.SessionInfo{}, fmt.Errorf("Failed to check for basic info existence: %w", err)
	}

	if hasInfo {
		return session.SessionInfo{}, ErrAlreadyExists
	}

	userEmail, emailHash := a.s.EncryptData([]byte(basicInfo.Email))

	userId, err := q.CreateUser(ctx, emailHash, userEmail)

	if err != nil {
		return session.SessionInfo{}, fmt.Errorf("Failed to create new user: %w", err)
	}

	_, err = a.m.GetSelectingEncrypter(ctx, fmt.Sprintf("user_%d", userId))

	if err != nil {
		return session.SessionInfo{}, fmt.Errorf("Failed to create selector for user: %w", err)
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
		return session.SessionInfo{}, fmt.Errorf("Failed to insert basic auth info into database: %w", err)
	}

	redirectURL := fmt.Sprintf("https://tracknoteapp.com/account/basic/create/page?verification_id=%s", verString)

	htmlContent := fmt.Sprintf(`You are recieving this email because an account with TrackNote was registered using this email.
If you did not register with us, please disregard the email.
If you did register with us, please click the following link.
<a href="%s">%s</a>`,
		redirectURL, redirectURL,
	)

	textContent := fmt.Sprintf(`You are recieving this email because an account with TrackNote was registered using this email.
If you did not register with us, please disregard the email.
If you did register with us, please copy the following link into your browser.
%s`, redirectURL)

	_, err = a.c.SendEmail(ctx, email.CreateMessage("Verify your email", htmlContent, textContent, string(userEmail)))

	if err != nil {
		return session.SessionInfo{}, fmt.Errorf("Failed to send verification email: %w", err)
	}

	pool := middleware.GetPool(ctx)

	time.AfterFunc(35*time.Minute, func() {
		queries.New(pool).DeleteIfExpired(context.Background(), userId)
	})

	s := session.SessionInfo{}
	s.UserID = userId

	return s, nil
}

func (a *BasicAuthenticator) GetHandler() http.Handler {
	m := http.NewServeMux()

	m.HandleFunc("POST /create/new", func(w http.ResponseWriter, r *http.Request) {
		logger := middleware.GetLogger(r.Context())

		var i BasicAuthInfo

		body, err := io.ReadAll(r.Body)

		if err != nil {
			logger.Error("Failed to read create request", "error", err)
			http.Error(w, "Failed to create new user", http.StatusInternalServerError)
			return
		}

		err = json.Unmarshal(body, &i)

		if err != nil {
			logger.Error("Failed to unmarshal creation request", "error", err)
			http.Error(w, "Failed to create new user", http.StatusInternalServerError)
			return
		}

		q, tx := middleware.GetQueries(r.Context())

		_, err = a.CreateUser(r.Context(), q, &i)

		if err != nil {
			logger.Error("Failed to create new user", "error", err)
			http.Error(w, "Failed to create new user", http.StatusInternalServerError)
			return
		}

		err = tx.Commit(r.Context())

		if err != nil {
			logger.Error("Failed to commit user creation", "error", err)
			http.Error(w, "Failed to create new user", http.StatusInternalServerError)
			return
		}

		w.WriteHeader(200)
		w.Write([]byte("Created new user"))
	})

	m.HandleFunc("POST /create/verify", func(w http.ResponseWriter, r *http.Request) {
		logger := middleware.GetLogger(r.Context())

		verId := r.URL.Query().Get("verification_id")

		now := time.Now()

		if verId == "" {
			logger.Error("No verification id given in the query url")
			http.Error(w, "Failed to verify new user", http.StatusInternalServerError)
			return
		}

		q, tx := middleware.GetQueries(r.Context())

		verInfo, err := q.GetBasicEmailVerificationInfo(r.Context(), pgtype.Text{
			String: verId,
			Valid:  true,
		})

		if err != nil {
			logger.Error("Failed to get verification info for the given id", "verification id", verId, "error", err)
			http.Error(w, "Failed to verify new user", http.StatusInternalServerError)
			return
		}

		if verInfo.VerifyExpiry.Time.Before(now) {
			logger.Error("Verification info expired", "verification id", verId)
			http.Error(w, "Failed to verify new user", http.StatusInternalServerError)

			return
		}

		err = q.VerifyUserEmail(r.Context(), verInfo.UserID)

		if err != nil {
			logger.Error("Failed to update verification info", "verification id", verId, "error", err)
			http.Error(w, "Failed to verify new user", http.StatusInternalServerError)
			return
		}

		err = tx.Commit(r.Context())

		if err != nil {
			logger.Error("Failed to commit verification", "verification id", verId, "error", err)
			http.Error(w, "Failed to verify new user", http.StatusInternalServerError)
			return
		}

		w.WriteHeader(http.StatusOK)
	})

	m.HandleFunc("GET /create/page", func(w http.ResponseWriter, r *http.Request) {
		w.Write([]byte(`<!DOCTYPE html>
<html>
	<head>
		<title>TrackNote Account Verification</title>
	</head>
	<body>
		<p id="result">Please wait while your account gets verified</p>
	<body>
	<script>
		const res = document.getElementById("result")
		const params = new URLSearchParams(window.location.search);

		fetch("/account/basic/create/verify?verification_id=" + params.get("verification_id"), {
			method: "POST",
		}).then(r => {
			if (!r.ok) {
				res.innerText = "Account Verification Failed";
			} else {
				res.innerText = "Account Verification Succeeded";
			}
		})
	</script>
</html>`))
	})

	m.HandleFunc("POST /verify", func(w http.ResponseWriter, r *http.Request) {
		logger := middleware.GetLogger(r.Context())

		i := BasicAuthInfo{}

		body, err := io.ReadAll(r.Body)

		if err != nil {
			logger.Error("Failed to read verify request", "error", err)
			http.Error(w, "Failed to verify user", http.StatusInternalServerError)
			return
		}

		err = json.Unmarshal(body, &i)

		if err != nil {
			logger.Error("Failed to unmarshal creation request", "error", err)
			http.Error(w, "Failed to verify user", http.StatusInternalServerError)
			return
		}

		q, tx := middleware.GetQueries(r.Context())

		s, err := a.AuthenticateUser(r.Context(), q, &i)

		if err != nil {
			logger.Error("Failed to verify user", "error", err)
			http.Error(w, "Failed to verify user", http.StatusInternalServerError)
			return
		}

		err = tx.Commit(r.Context())

		if err != nil {
			logger.Error("Failed to commit session verification", "error", err)
			http.Error(w, "Failed to verify user", http.StatusInternalServerError)
			return
		}

		session.SetSessionCookie(w, s)
		w.WriteHeader(http.StatusOK)
	})

	return m
}
