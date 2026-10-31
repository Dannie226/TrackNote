package main

import (
	"context"
	"fmt"
	"net/http"

	"github.com/Dannie226/TrackNote/server/internal/auth"
	"github.com/Dannie226/TrackNote/server/internal/email"
	"github.com/Dannie226/TrackNote/server/internal/keys"
	"github.com/Dannie226/TrackNote/server/internal/middleware"
	"github.com/Dannie226/TrackNote/server/internal/routes"
	"github.com/Dannie226/TrackNote/server/internal/storage"
	"github.com/aws/aws-sdk-go-v2/aws"
	"github.com/aws/aws-sdk-go-v2/config"
	"github.com/aws/aws-sdk-go-v2/credentials/ec2rolecreds"
	"github.com/jackc/pgx/v5/pgxpool"
)

func getServeMux(pool *pgxpool.Pool, cfg *Config, awsCfg aws.Config, m *keys.KeyManager) (http.Handler, error) {
	mux := http.NewServeMux()

	userSelector, err := m.GetSelectingEncryptor(context.Background(), "user_selector")

	if err != nil {
		return nil, fmt.Errorf("Failed to get user selector: %w", err)
	}

	client := email.NewClient(cfg.Email)

	basicAuthenticator := auth.NewBasicAuthenticator(userSelector, m, client)
	googleOIDC, err := auth.NewOIDCAuthenticator(
		pool, m, userSelector,
		"https://accounts.google.com",
		cfg.ClientID, cfg.ClientSecret,
		"https://tracknoteapp.com/account/verify/google_oicd/redirect",
		"https://tracknoteapp.com/account/create/google_oicd/redirect",
	)

	if err != nil {
		return nil, fmt.Errorf("Failed to create google OIDC authenticator: %w", err)
	}

	storage := storage.NewFileStore(awsCfg, "tracknote-bucket")

	mux.HandleFunc("POST /account/create/basic/new", routes.BasicAuthenticationCreate(basicAuthenticator))
	mux.HandleFunc("POST /account/create/basic/verify", routes.BasicAuthenticationVerifyNew(basicAuthenticator))
	mux.HandleFunc("GET /account/create/basic/page", routes.GetBasicAuthVerifyPage)

	mux.HandleFunc("POST /account/verify/basic", routes.BasicAuthenticationVerify(basicAuthenticator))

	mux.HandleFunc("POST /account/create/google_oidc", googleOIDC.CreateRedirectHandler)
	mux.HandleFunc("POST /account/create/google_oidc/redirect", routes.OIDCAuthenticationCreate(googleOIDC))

	mux.HandleFunc("POST /account/verify/google_oidc", googleOIDC.CreateRedirectHandler)
	mux.HandleFunc("POST /account/verify/google_oidc/redirect", routes.OIDCAuthenticationCreate(googleOIDC))

	mux.HandleFunc("POST /notes/share", routes.ShareNote)
	mux.HandleFunc("POST /notes/unshare", routes.UnshareNote)

	mux.HandleFunc("POST /notes/upload_token", routes.CreateUploadToken)
	mux.HandleFunc("POST /notes/upload", routes.UploadNoteFile(storage))
	mux.HandleFunc("GET /notes/get_note/{filename}", routes.GetNoteFile(storage))
	mux.HandleFunc("POST /notes/delete", routes.DeleteNoteFile(storage))

	return middleware.StackMiddleware(
		mux,
		middleware.LoggingMiddleware,
		middleware.MaxBytesMiddleware(4*1024, 8*1024*1024*1024, map[string]bool{
			"/notes/upload": true,
		}),
		middleware.SqlMiddleware(pool),
		middleware.AuthMiddleware([]string{
			"/account/create",
			"/account/verify",
		}, userSelector, m),
	), nil
}
