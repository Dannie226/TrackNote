package main

import (
	"context"
	"fmt"
	"net/http"

	"github.com/Dannie226/TrackNote/server/internal/auth"
	"github.com/Dannie226/TrackNote/server/internal/keys"
	"github.com/Dannie226/TrackNote/server/internal/middleware"
	"github.com/Dannie226/TrackNote/server/internal/routes"
	"github.com/jackc/pgx/v5/pgxpool"
)

func getServeMux(pool *pgxpool.Pool, cfg *Config, m *keys.KeyManager) (http.Handler, error) {
	mux := http.NewServeMux()

	userSelector, err := m.GetSelectingEncryptor(context.Background(), "user_selector")

	if err != nil {
		return nil, fmt.Errorf("Failed to get user selector: %w", err)
	}

	basicAuthenticator := auth.NewBasicAuthenticator(userSelector, m)
	googleOIDC, err := auth.NewOIDCAuthenticator(
		pool, m,
		"https://accounts.google.com",
		cfg.ClientID, cfg.ClientSecret,
		"https://tracknoteapp.com/account/verify/google_oicd/redirect",
		"https://tracknoteapp.com/account/create/google_oicd/redirect",
	)

	if err != nil {
		return nil, fmt.Errorf("Failed to create google OIDC authenticator: %w", err)
	}

	mux.HandleFunc("POST /account/create/basic", routes.BasicAuthenticationCreate(basicAuthenticator))

	return middleware.StackMiddleware(
		mux,
		middleware.LoggingMiddleware,
		middleware.MaxBytesMiddleware(4*1024),
		middleware.SqlMiddleware(pool),
		middleware.AuthMiddleware([]string{
			"/account/create",
			"/account/verify",
		}),
	)
}
