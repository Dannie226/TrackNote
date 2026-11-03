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

	verifyRedirectURL string
	createRedirectURL string
}

type OIDCInfo struct {
	State       string
	OIDCCode    string
	ClientNonce string
}

func NewOIDCAuthenticator(
	pool *pgxpool.Pool, m *keys.KeyManager, s *keys.SelectingEncrypter,
	issuer, clientID, clientSecret string,
	verifyRedirectURL, createRedirectURL string,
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

		verifyRedirectURL: verifyRedirectURL,
		createRedirectURL: createRedirectURL,
	}, nil
}

func (a *OIDCAuthenticator) redirHandler(w http.ResponseWriter, r *http.Request, s string) {
	logger := middleware.GetLogger(r.Context())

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

	c := make(chan []byte)

	_, loaded := a.waitMap.LoadOrStore(waitNonce, c)

	if loaded {
		logger.Error("Collision in wait nonces", "error", err)
		w.WriteHeader(http.StatusInternalServerError)
		return
	}

	state := [32]byte{}

	rand.Read(state[:])

	encState := base64.RawURLEncoding.EncodeToString(state[:])

	q, tx := middleware.GetQueries(r.Context())

	err = q.AddOICDAuthState(r.Context(), a.issuer, state[:], n)

	if err != nil {
		logger.Error("Failed to add OIDC state to database", "error", err)
		w.WriteHeader(http.StatusInternalServerError)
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
	a.redirHandler(w, r, a.verifyRedirectURL)
}

func (a *OIDCAuthenticator) CreateRedirectHandler(w http.ResponseWriter, r *http.Request) {
	a.redirHandler(w, r, a.createRedirectURL)
}

type oidcClaims struct {
	Subject string `json:"sub"`
	Email   string `json:"email"`
}

func (a *OIDCAuthenticator) getSubjectClaim(ctx context.Context, q *queries.Queries, info *OIDCInfo) (oidcClaims, string, error) {
	returnedState, err := base64.RawURLEncoding.DecodeString(info.State)

	if err != nil {
		return oidcClaims{}, "", fmt.Errorf("Failed to decode returned state: %w", err)
	}

	clientNonce, err := q.DeleteOICDAuthState(ctx, returnedState, a.issuer)

	if err != nil {
		return oidcClaims{}, "", fmt.Errorf("Failed to check if database has state: %w", err)
	}

	oauth2Token, err := a.cfg.Exchange(ctx, info.OIDCCode)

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

func (a *OIDCAuthenticator) AuthenticateUser(ctx context.Context, q *queries.Queries, info any) (SessionInfo, error) {
	oidcInfo, ok := info.(*OIDCInfo)

	if !ok {
		return SessionInfo{}, ErrIncorrectInfo
	}

	claims, clientNonce, err := a.getSubjectClaim(ctx, q, oidcInfo)

	if err != nil {
		return SessionInfo{}, err
	}

	if clientNonce != oidcInfo.ClientNonce {
		return SessionInfo{}, fmt.Errorf("Client nonce mismatch")
	}

	id, err := q.GetSubjectUserID(ctx, claims.Subject, a.issuer)

	if err != nil && !errors.Is(err, pgx.ErrNoRows) {
		return SessionInfo{}, fmt.Errorf("Failed to check for user id in database: %w", err)
	}

	if err != nil {
		return SessionInfo{}, ErrAuthenticationFailed
	}

	s := SessionInfo{}
	s.UserID = id

	err = setSessionID(ctx, q, &s)

	if err != nil {
		return SessionInfo{}, fmt.Errorf("Failed to set user session id: %w", err)
	}

	a.sendSessionID(clientNonce, s.SessionID)

	return s, nil
}

func (a *OIDCAuthenticator) CreateUser(ctx context.Context, q *queries.Queries, info any) (SessionInfo, error) {
	oidcInfo, ok := info.(*OIDCInfo)

	if !ok {
		return SessionInfo{}, ErrIncorrectInfo
	}

	claims, clientNonce, err := a.getSubjectClaim(ctx, q, oidcInfo)

	if err != nil {
		return SessionInfo{}, err
	}

	if clientNonce != oidcInfo.ClientNonce {
		return SessionInfo{}, fmt.Errorf("Client nonce mismatch")
	}

	_, err = q.GetSubjectUserID(ctx, claims.Subject, a.issuer)

	if err == nil {
		return SessionInfo{}, ErrAlreadyExists
	}

	if !errors.Is(err, pgx.ErrNoRows) {
		return SessionInfo{}, fmt.Errorf("Failed to check for subject in database: %w", err)
	}

	email, emailHash := a.s.EncryptData([]byte(claims.Email))

	userId, err := q.CreateUser(ctx, emailHash, email)

	if err != nil {
		return SessionInfo{}, fmt.Errorf("Failed to create new user: %w", err)
	}

	_, err = a.m.GetSelectingEncryptor(ctx, fmt.Sprintf("user_%d", userId))

	if err != nil {
		return SessionInfo{}, fmt.Errorf("Failed to create selector for user: %w", err)
	}

	err = q.CreateOICDInfo(ctx, userId, a.issuer, claims.Subject)

	if err != nil {
		return SessionInfo{}, fmt.Errorf("Failed to create OICD authentication info: %w", err)
	}

	s := SessionInfo{}
	s.UserID = userId

	err = setSessionID(ctx, q, &s)

	if err != nil {
		return SessionInfo{}, fmt.Errorf("Failed to set user session id: %w", err)
	}

	a.sendSessionID(clientNonce, s.SessionID)

	return s, nil
}
