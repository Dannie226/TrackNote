package routes

import (
	"crypto/rand"
	"encoding/base64"
	"net/http"
	"time"

	"github.com/Dannie226/TrackNote/server/internal/auth"
	"github.com/Dannie226/TrackNote/server/internal/middleware"
	"github.com/jackc/pgx/v5/pgtype"
)

func OIDCAuthenticationCreate(a auth.Authenticator) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		logger := middleware.GetLogger(r.Context())

		i := auth.OIDCInfo{}

		i.OIDCCode = r.URL.Query().Get("code")
		i.State = r.URL.Query().Get("state")

		q, tx := middleware.GetQueries(r.Context())

		_, err := a.CreateUser(r.Context(), q, &i)

		if err != nil {
			logger.Error("Failed to create user", "error", err)
			http.Error(w, "Failed to create user", http.StatusInternalServerError)
			return
		}

		err = tx.Commit(r.Context())

		if err != nil {
			logger.Error("Failed to commit new user", "error", err)
			http.Error(w, "Failed to create user", http.StatusInternalServerError)
			return
		}

		w.WriteHeader(http.StatusOK)
	}
}

func OIDCAuthenticatorVerify(a auth.Authenticator) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		logger := middleware.GetLogger(r.Context())

		i := auth.OIDCInfo{}

		i.OIDCCode = r.URL.Query().Get("code")
		i.State = r.URL.Query().Get("state")

		q, tx := middleware.GetQueries(r.Context())

		id, err := a.AuthenticateUser(r.Context(), q, &i)

		if err != nil {
			logger.Error("Failed to authenticate user", "error", err)
			http.Error(w, "Failed to authenticate user", http.StatusInternalServerError)
			return
		}

		sessionID := [24]byte{}
		rand.Read(sessionID[:])

		exp := time.Now().Add(2 * time.Hour)

		err = q.SetUserSession(r.Context(), sessionID[:], pgtype.Timestamptz{
			Time:  exp,
			Valid: true,
		}, id)

		if err != nil {
			logger.Error("Failed to update user session id", "error", err)
			http.Error(w, "Failed to authenticate user", http.StatusInternalServerError)
			return
		}

		err = tx.Commit(r.Context())

		if err != nil {
			logger.Error("Failed to commit session id", "error", err)
			http.Error(w, "Failed to authenticate user", http.StatusInternalServerError)
			return
		}

		sessionStr := base64.RawURLEncoding.EncodeToString(sessionID[:])

		c := http.Cookie{
			Name:     "TrackNote_SessionID",
			Value:    sessionStr,
			Path:     "/",
			Expires:  exp,
			Secure:   true,
			HttpOnly: true,
			SameSite: http.SameSiteStrictMode,
		}

		http.SetCookie(w, &c)
		w.WriteHeader(http.StatusOK)
	}
}
