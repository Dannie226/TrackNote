package auth

import (
	"context"
	"crypto/rand"
	"encoding/base64"
	"errors"
	"fmt"
	"net/http"
	"sync"

	"github.com/Dannie226/TrackNote/server/internal/keys"
	"github.com/Dannie226/TrackNote/server/internal/middleware"
	"github.com/Dannie226/TrackNote/server/internal/queries"
	"github.com/Dannie226/TrackNote/server/internal/session"
	"github.com/coreos/go-oidc"
	"github.com/jackc/pgx/v5"
	"github.com/jackc/pgx/v5/pgxpool"
	"golang.org/x/oauth2"
)

type OIDCAuthenticator struct {
	provider *oidc.Provider
	cfg      *oauth2.Config
	verifier *oidc.IDTokenVerifier
	pool     *pgxpool.Pool
	issuer   string
	m        *keys.KeyManager
	s        *keys.SelectingEncrypter

	waitMap sync.Map

	redirectBase string
	pathBase     string
	name         string
}

type OIDCInfo struct {
	State    string
	OIDCCode string
}

func NewOIDCAuthenticator(
	pool *pgxpool.Pool, m *keys.KeyManager, s *keys.SelectingEncrypter,
	issuer, clientID, clientSecret string,
	redirectBase, pathBase, name string,
) (*OIDCAuthenticator, error) {
	provider, err := oidc.NewProvider(context.Background(), issuer)

	if err != nil {
		return nil, fmt.Errorf("Failed to create OIDC provider: %w", err)
	}

	cfg := &oauth2.Config{
		ClientID:     clientID,
		ClientSecret: clientSecret,
		Endpoint:     provider.Endpoint(),
		Scopes:       []string{oidc.ScopeOpenID, "profile", "email"},
	}

	ver := provider.Verifier(&oidc.Config{
		ClientID: clientID,
	})

	return &OIDCAuthenticator{
		provider: provider,
		cfg:      cfg,
		verifier: ver,
		pool:     pool,
		issuer:   issuer,
		m:        m,
		s:        s,
		waitMap:  sync.Map{},

		redirectBase: redirectBase,
		pathBase:     pathBase,
		name:         name,
	}, nil
}

func (a *OIDCAuthenticator) redirHandler(w http.ResponseWriter, r *http.Request, s string) {
	logger := middleware.GetLogger(r.Context())
	pool := middleware.GetPool(r.Context())

	waitNonce := r.URL.Query().Get("oidc_wait_nonce")

	if len(waitNonce) != base64.URLEncoding.EncodedLen(32) {
		logger.Error("No OIDC wait nonce given")
		w.WriteHeader(http.StatusInternalServerError)
		return
	}

	n, err := base64.URLEncoding.DecodeString(waitNonce)

	if err != nil {
		logger.Error("Failed to decode oidc wait nonce", "error", err)
		w.WriteHeader(http.StatusInternalServerError)
		return
	}

	c := make(chan []byte, 1)

	_, loaded := a.waitMap.LoadOrStore(waitNonce, c)

	if loaded {
		logger.Error("Collision in wait nonces", "error", err)
		w.WriteHeader(http.StatusInternalServerError)
		return
	}

	state := [32]byte{}

	rand.Read(state[:])

	encState := base64.RawURLEncoding.EncodeToString(state[:])

	tx, err := pool.BeginTx(r.Context(), pgx.TxOptions{
		IsoLevel:   pgx.RepeatableRead,
		AccessMode: pgx.ReadWrite,
	})

	if err != nil {
		logger.Error("Failed to create redirect transaction", "error", err)
		w.WriteHeader(http.StatusInternalServerError)
		return
	}

	q := queries.New(tx)

	err = q.AddOIDCAuthState(r.Context(), a.issuer, state[:], n)

	if err != nil {
		logger.Error("Failed to add OIDC state to database", "error", err)
		w.WriteHeader(http.StatusInternalServerError)

		err = tx.Rollback(context.Background())

		if err != nil {
			logger.Error("Failed to rollback redirect transaction", "error", err)
		}

		return

	}

	err = tx.Commit(r.Context())

	if err != nil {
		logger.Error("Failed to commit OIDC state", "error", err)
		w.WriteHeader(http.StatusInternalServerError)
		return
	}

	w.Write([]byte(a.cfg.AuthCodeURL(encState, oauth2.SetAuthURLParam("redirect_uri", s))))
}

func (a *OIDCAuthenticator) waitForSessionID(n string) []byte {
	c, found := a.waitMap.Load(n)

	if !found {
		return nil
	}

	return <-(c.(chan []byte))
}

func (a *OIDCAuthenticator) sendSessionID(n string, s []byte) {
	c, found := a.waitMap.Load(n)

	if !found {
		return
	}

	ch := c.(chan []byte)

	ch <- s
	close(ch)

	a.waitMap.Delete(n)
}

func (a *OIDCAuthenticator) VerifyRedirectHandler(w http.ResponseWriter, r *http.Request) {
	redirectURL := a.redirectBase + a.pathBase + a.name + "/verify/redirect"
	a.redirHandler(w, r, redirectURL)
}

type oidcClaims struct {
	Subject string `json:"sub"`
	Email   string `json:"email"`
}

func (a *OIDCAuthenticator) getSubjectClaim(ctx context.Context, q *queries.Queries, callbackURI string, info *OIDCInfo) (oidcClaims, string, error) {
	returnedState, err := base64.RawURLEncoding.DecodeString(info.State)

	if err != nil {
		return oidcClaims{}, "", fmt.Errorf("Failed to decode returned state: %w", err)
	}

	clientNonce, err := q.DeleteOIDCAuthState(ctx, returnedState, a.issuer)

	if err != nil {
		return oidcClaims{}, "", fmt.Errorf("Failed to check if database has state: %w", err)
	}

	oauth2Token, err := a.cfg.Exchange(
		ctx,
		info.OIDCCode,
		oauth2.SetAuthURLParam("redirect_uri", callbackURI),
	)

	if err != nil {
		return oidcClaims{}, "", fmt.Errorf("Failed to get oauth token: %w", err)
	}

	rawIDToken, ok := oauth2Token.Extra("id_token").(string)

	if !ok {
		return oidcClaims{}, "", fmt.Errorf("Failed to get OpenID Connect ID Token")
	}

	idToken, err := a.verifier.Verify(ctx, rawIDToken)

	if err != nil {
		return oidcClaims{}, "", fmt.Errorf("Verification of OpenID Connect token failed: %w", err)
	}

	var claims oidcClaims

	if err := idToken.Claims(&claims); err != nil {
		return oidcClaims{}, "", fmt.Errorf("Failed to unmarshal claims: %w", err)
	}

	return claims, base64.URLEncoding.EncodeToString(clientNonce), nil
}

func (a *OIDCAuthenticator) AuthenticateUser(ctx context.Context, q *queries.Queries, info any) (session.SessionInfo, error) {
	oidcInfo, ok := info.(*OIDCInfo)

	if !ok {
		return session.SessionInfo{}, ErrIncorrectInfo
	}

	redirectURL := a.redirectBase + a.pathBase + a.name + "/verify/redirect"
	claims, clientNonce, err := a.getSubjectClaim(ctx, q, redirectURL, oidcInfo)

	if err != nil {
		return session.SessionInfo{}, err
	}

	id, err := q.GetSubjectUserID(ctx, claims.Subject, a.issuer)

	if err != nil && !errors.Is(err, pgx.ErrNoRows) {
		return session.SessionInfo{}, fmt.Errorf("Failed to check for user id in database: %w", err)
	}

	if err != nil {
		return session.SessionInfo{}, ErrAuthenticationFailed
	}

	s := session.SessionInfo{}
	s.UserID = id

	err = session.SetSessionID(ctx, q, &s)

	if err != nil {
		return session.SessionInfo{}, fmt.Errorf("Failed to set user session id: %w", err)
	}

	a.sendSessionID(clientNonce, s.SessionID)

	return s, nil
}

func (a *OIDCAuthenticator) CreateUser(ctx context.Context, q *queries.Queries, info any) (session.SessionInfo, error) {
	oidcInfo, ok := info.(*OIDCInfo)

	if !ok {
		return session.SessionInfo{}, ErrIncorrectInfo
	}

	redirectURL := a.redirectBase + a.pathBase + a.name + "/create/redirect"
	claims, clientNonce, err := a.getSubjectClaim(ctx, q, redirectURL, oidcInfo)

	if err != nil {
		return session.SessionInfo{}, err
	}

	_, err = q.GetSubjectUserID(ctx, claims.Subject, a.issuer)

	if err == nil {
		return session.SessionInfo{}, ErrAlreadyExists
	}

	if !errors.Is(err, pgx.ErrNoRows) {
		return session.SessionInfo{}, fmt.Errorf("Failed to check for subject in database: %w", err)
	}

	email, emailHash := a.s.EncryptData([]byte(claims.Email))

	id, err := q.GetUserIDByEmail(ctx, emailHash)

	if err != nil && !errors.Is(err, pgx.ErrNoRows) {
		return session.SessionInfo{}, fmt.Errorf("Failed to check if user exists: %w", err)
	}

	var userId int64

	if errors.Is(err, pgx.ErrNoRows) {
		uid, err := q.CreateUser(ctx, emailHash, email)

		if err != nil {
			return session.SessionInfo{}, fmt.Errorf("Failed to create new user: %w", err)
		}

		userId = uid
	} else {
		userId = id
	}

	_, err = a.m.GetSelectingEncrypter(ctx, fmt.Sprintf("user_%d", userId))

	if err != nil {
		return session.SessionInfo{}, fmt.Errorf("Failed to create selector for user: %w", err)
	}

	err = q.CreateOIDCInfo(ctx, userId, a.issuer, claims.Subject)

	if err != nil {
		return session.SessionInfo{}, fmt.Errorf("Failed to create OIDC authentication info: %w", err)
	}

	s := session.SessionInfo{}
	s.UserID = userId

	err = session.SetSessionID(ctx, q, &s)

	if err != nil {
		return session.SessionInfo{}, fmt.Errorf("Failed to set user session id: %w", err)
	}

	a.sendSessionID(clientNonce, s.SessionID)

	return s, nil
}

func (a *OIDCAuthenticator) GetHandler() http.Handler {
	mux := http.NewServeMux()

	mux.HandleFunc("POST /create/create", func(w http.ResponseWriter, r *http.Request) {
		redirectURL := a.redirectBase + a.pathBase + a.name + "/create/redirect"
		a.redirHandler(w, r, redirectURL)
	})

	mux.HandleFunc("GET /create/redirect", func(w http.ResponseWriter, r *http.Request) {
		logger := middleware.GetLogger(r.Context())
		pool := middleware.GetPool(r.Context())

		i := OIDCInfo{}

		i.OIDCCode = r.URL.Query().Get("code")
		i.State = r.URL.Query().Get("state")

		tx, err := pool.BeginTx(r.Context(), pgx.TxOptions{
			IsoLevel:   pgx.RepeatableRead,
			AccessMode: pgx.ReadWrite,
		})

		if err != nil {
			logger.Error("Failed to start OIDC transaction", "error", err)
			http.Error(w, "Failed to create user", http.StatusInternalServerError)
			return
		}

		q := queries.New(tx)

		_, err = a.CreateUser(r.Context(), q, &i)

		if err != nil {
			logger.Error("Failed to create user", "error", err)
			http.Error(w, "Failed to create user", http.StatusInternalServerError)
			err = tx.Rollback(context.Background())

			if err != nil {
				logger.Error("Failed to rollback transaction", "error", err)
			}
			return
		}

		err = tx.Commit(r.Context())

		if err != nil {
			logger.Error("Failed to commit new user", "error", err)
			http.Error(w, "Failed to create user", http.StatusInternalServerError)
			return
		}

		w.WriteHeader(http.StatusOK)
	})

	mux.HandleFunc("POST /create/wait", func(w http.ResponseWriter, r *http.Request) {
		logger := middleware.GetLogger(r.Context())

		waitNonce := r.URL.Query().Get("oidc_wait_nonce")

		if len(waitNonce) != base64.URLEncoding.EncodedLen(32) {
			logger.Error("No OIDC wait nonce given")
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		_, err := base64.URLEncoding.DecodeString(waitNonce)

		if err != nil {
			logger.Error("Failed to decode oidc wait nonce", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		sessionId := a.waitForSessionID(waitNonce)

		idStr := base64.URLEncoding.AppendEncode(nil, sessionId)

		w.WriteHeader(http.StatusOK)
		w.Write(idStr)
	})

	mux.HandleFunc("GET /verify/verify", func(w http.ResponseWriter, r *http.Request) {
		redirectURL := a.redirectBase + a.pathBase + a.name + "/verify/redirect"
		a.redirHandler(w, r, redirectURL)
	})

	mux.HandleFunc("GET /verify/redirect", func(w http.ResponseWriter, r *http.Request) {
		logger := middleware.GetLogger(r.Context())
		pool := middleware.GetPool(r.Context())

		i := OIDCInfo{}

		i.OIDCCode = r.URL.Query().Get("code")
		i.State = r.URL.Query().Get("state")

		tx, err := pool.BeginTx(r.Context(), pgx.TxOptions{
			IsoLevel:   pgx.RepeatableRead,
			AccessMode: pgx.ReadWrite,
		})

		if err != nil {
			logger.Error("Failed to start OIDC transaction", "error", err)
			http.Error(w, "Failed to authenticate user", http.StatusInternalServerError)
			return
		}

		q := queries.New(tx)

		s, err := a.AuthenticateUser(r.Context(), q, &i)

		if err != nil {
			logger.Error("Failed to authenticate user", "error", err)
			http.Error(w, "Failed to authenticate user", http.StatusInternalServerError)

			err = tx.Rollback(context.Background())

			if err != nil {
				logger.Error("Failed to rollback transaction", "error", err)
			}

			return
		}

		err = tx.Commit(r.Context())

		if err != nil {
			logger.Error("Failed to commit session id", "error", err)
			http.Error(w, "Failed to authenticate user", http.StatusInternalServerError)
			return
		}

		session.SetSessionCookie(w, s)
		w.WriteHeader(http.StatusOK)
	})

	mux.HandleFunc("POST /verify/wait", func(w http.ResponseWriter, r *http.Request) {
		logger := middleware.GetLogger(r.Context())

		waitNonce := r.URL.Query().Get("oidc_wait_nonce")

		if len(waitNonce) != base64.URLEncoding.EncodedLen(32) {
			logger.Error("No OIDC wait nonce given")
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		_, err := base64.URLEncoding.DecodeString(waitNonce)

		if err != nil {
			logger.Error("Failed to decode oidc wait nonce", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		sessionId := a.waitForSessionID(waitNonce)

		idStr := base64.URLEncoding.AppendEncode(nil, sessionId)

		w.WriteHeader(http.StatusOK)
		w.Write(idStr)
	})

	return http.StripPrefix(a.pathBase+a.name, mux)
}
