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

	mux.HandleFunc("POST /account/create/basic/new", routes.BasicAuthenticationCreate(basicAuthenticator))
	mux.HandleFunc("POST /account/create/basic/verify", routes.BasicAuthenticationVerifyNew(basicAuthenticator))
	mux.HandleFunc("POST /account/create/basic/page", func(w http.ResponseWriter, r *http.Request) {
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

		fetch("account/create/basic/verify?verification_id=" + params.get("verification_id"), {
			method: "POST",
		}).then(r => {
			if (!response.ok) {
				res.innerText = "Account Verification Failed";
			} else {
				res.innerText = "Account Verification Succeeded";
			}
		})
	</script>
</html>`))
	})
	mux.HandleFunc("POST /account/verify/basic", routes.BasicAuthenticationVerify(basicAuthenticator))

	mux.HandleFunc("POST /account/create/google_oidc", googleOIDC.CreateRedirectHandler)
	mux.HandleFunc("POST /account/create/google_oidc/redirect", routes.OIDCAuthenticationCreate(googleOIDC))

	mux.HandleFunc("POST /account/verify/google_oidc", googleOIDC.CreateRedirectHandler)
	mux.HandleFunc("POST /account/verify/google_oidc/redirect", routes.OIDCAuthenticationCreate(googleOIDC))

	return middleware.StackMiddleware(
		mux,
		middleware.LoggingMiddleware,
		middleware.MaxBytesMiddleware(4*1024),
		middleware.SqlMiddleware(pool),
		middleware.AuthMiddleware([]string{
			"/account/create",
			"/account/verify",
		}),
	), nil
}
