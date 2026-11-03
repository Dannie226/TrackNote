package routes

import (
	"net/http"

	"github.com/Dannie226/TrackNote/server/internal/auth"
	"github.com/Dannie226/TrackNote/server/internal/middleware"
)

func OIDCAuthenticationCreate(a auth.Authenticator) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		logger := middleware.GetLogger(r.Context())

		i := auth.OIDCInfo{}

		i.OIDCCode = r.URL.Query().Get("code")
		i.State = r.URL.Query().Get("state")

		q, tx := middleware.GetQueries(r.Context())

		s, err := a.CreateUser(r.Context(), q, &i)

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

		setSessionCookie(w, s)
		w.WriteHeader(http.StatusOK)
	}
}

func OIDCAuthenticationVerify(a auth.Authenticator) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		logger := middleware.GetLogger(r.Context())

		i := auth.OIDCInfo{}

		i.OIDCCode = r.URL.Query().Get("code")
		i.State = r.URL.Query().Get("state")

		q, tx := middleware.GetQueries(r.Context())

		s, err := a.AuthenticateUser(r.Context(), q, &i)

		if err != nil {
			logger.Error("Failed to authenticate user", "error", err)
			http.Error(w, "Failed to authenticate user", http.StatusInternalServerError)
			return
		}

		err = tx.Commit(r.Context())

		if err != nil {
			logger.Error("Failed to commit session id", "error", err)
			http.Error(w, "Failed to authenticate user", http.StatusInternalServerError)
			return
		}

		setSessionCookie(w, s)
		w.WriteHeader(http.StatusOK)
	}
}
