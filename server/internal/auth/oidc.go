package auth

import (
	"context"
	"crypto/rand"
	"encoding/base64"
	"errors"
	"fmt"
	"net/http"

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

	verifyRedirectURL string
	createRedirectURL string
}

type OIDCInfo struct {
	State    string
	OIDCCode string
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

		verifyRedirectURL: verifyRedirectURL,
		createRedirectURL: createRedirectURL,
	}, nil
}

func (a *OIDCAuthenticator) VerifyRedirectHandler(w http.ResponseWriter, r *http.Request) {
	logger := middleware.GetLogger(r.Context())

	state := [32]byte{}

	rand.Read(state[:])

	encState := base64.RawURLEncoding.EncodeToString(state[:])

	q := queries.New(a.pool)

	err := q.AddOICDAuthState(r.Context(), a.issuer, state[:])

	if err != nil {
		logger.Error("Failed to add OIDC state to database")
		w.WriteHeader(http.StatusInternalServerError)

	}

	cfg := *a.cfg
	cfg.RedirectURL = a.verifyRedirectURL

	http.Redirect(w, r, cfg.AuthCodeURL(encState), http.StatusFound)
}

func (a *OIDCAuthenticator) CreateRedirectHandler(w http.ResponseWriter, r *http.Request) {
	logger := middleware.GetLogger(r.Context())

	state := [32]byte{}

	rand.Read(state[:])

	encState := base64.RawURLEncoding.EncodeToString(state[:])

	q := queries.New(a.pool)

	err := q.AddOICDAuthState(r.Context(), a.issuer, state[:])

	if err != nil {
		logger.Error("Failed to add OIDC state to database")
		w.WriteHeader(http.StatusInternalServerError)

	}

	cfg := *a.cfg
	cfg.RedirectURL = a.createRedirectURL

	http.Redirect(w, r, cfg.AuthCodeURL(encState), http.StatusFound)
}

type oidcClaims struct {
	Subject string `json:"sub"`
	Email   string `json:"email"`
}

func (a *OIDCAuthenticator) getSubjectClaim(ctx context.Context, q *queries.Queries, info *OIDCInfo) (oidcClaims, error) {
	returnedState, err := base64.RawURLEncoding.DecodeString(info.State)

	if err != nil {
		return oidcClaims{}, fmt.Errorf("Failed to decode returned state: %w", err)
	}

	rows, err := q.DeleteOICDAuthState(ctx, returnedState, a.issuer)

	if err != nil {
		return oidcClaims{}, fmt.Errorf("Failed to check if database has state: %w", err)
	}

	if rows != 1 {
		return oidcClaims{}, fmt.Errorf("Database does not have returned state: %w", err)
	}

	oauth2Token, err := a.cfg.Exchange(ctx, info.OIDCCode)

	if err != nil {
		return oidcClaims{}, fmt.Errorf("Failed to get oauth token: %w", err)
	}

	rawIDToken, ok := oauth2Token.Extra("id_token").(string)

	if !ok {
		return oidcClaims{}, fmt.Errorf("Failed to get OpenID Connect ID Token")
	}

	idToken, err := a.verifier.Verify(ctx, rawIDToken)

	if err != nil {
		return oidcClaims{}, fmt.Errorf("Verification of OpenID Connect token failed: %w", err)
	}

	var claims oidcClaims

	if err := idToken.Claims(&claims); err != nil {
		return oidcClaims{}, fmt.Errorf("Failed to unmarshal claims: %w", err)
	}

	return claims, nil
}

func (a *OIDCAuthenticator) AuthenticateUser(ctx context.Context, q *queries.Queries, info any) (int64, error) {
	oidcInfo, ok := info.(*OIDCInfo)

	if !ok {
		return 0, ErrIncorrectInfo
	}

	claims, err := a.getSubjectClaim(ctx, q, oidcInfo)

	if err != nil {
		return 0, err
	}

	id, err := q.GetSubjectUserID(ctx, claims.Subject, a.issuer)

	if err != nil && !errors.Is(err, pgx.ErrNoRows) {
		return 0, fmt.Errorf("Failed to check for user id in database: %w", err)
	}

	if err != nil {
		return 0, ErrAuthenticationFailed
	}

	return id, nil
}

func (a *OIDCAuthenticator) CreateUser(ctx context.Context, q *queries.Queries, info any) (int64, error) {
	oidcInfo, ok := info.(*OIDCInfo)

	if !ok {
		return 0, ErrIncorrectInfo
	}

	claims, err := a.getSubjectClaim(ctx, q, oidcInfo)

	if err != nil {
		return 0, err
	}

	_, err = q.GetSubjectUserID(ctx, claims.Subject, a.issuer)

	if err == nil {
		return 0, ErrAlreadyExists
	}

	if !errors.Is(err, pgx.ErrNoRows) {
		return 0, fmt.Errorf("Failed to check for subject in database: %w", err)
	}

	email, emailHash := a.s.EncryptData([]byte(claims.Email))

	userId, err := q.CreateUser(ctx, emailHash, email)

	if err != nil {
		return 0, fmt.Errorf("Failed to create new user: %w", err)
	}

	_, err = a.m.GetSelectingEncryptor(ctx, fmt.Sprintf("user_%d", userId))

	if err != nil {
		return 0, fmt.Errorf("Failed to create selector for user: %w", err)
	}

	err = q.CreateOICDInfo(ctx, userId, a.issuer, claims.Subject)

	if err != nil {
		return 0, fmt.Errorf("Failed to create OICD authentication info: %w", err)
	}

	return userId, nil
}
