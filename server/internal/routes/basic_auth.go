package routes

import (
	"crypto/rand"
	"encoding/base64"
	"encoding/json"
	"io"
	"net/http"
	"time"

	"github.com/Dannie226/TrackNote/server/internal/auth"
	"github.com/Dannie226/TrackNote/server/internal/middleware"
	"github.com/jackc/pgx/v5/pgtype"
)

func BasicAuthenticationCreate(a auth.Authenticator) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		logger := middleware.GetLogger(r.Context())

		var i auth.BasicAuthInfo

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
	}
}

func BasicAuthenticationVerifyNew(a auth.Authenticator) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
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
	}
}

func BasicAuthenticationVerify(a auth.Authenticator) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		logger := middleware.GetLogger(r.Context())

		i := auth.BasicAuthInfo{}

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

		id, err := a.AuthenticateUser(r.Context(), q, &i)

		if err != nil {
			logger.Error("Failed to verify user", "error", err)
			http.Error(w, "Failed to verify user", http.StatusInternalServerError)
			return
		}

		sessionID := [24]byte{}

		rand.Read(sessionID[:])

		sessionStr := base64.RawURLEncoding.EncodeToString(sessionID[:])
		exp := time.Now().Add(2 * time.Hour)

		err = q.SetUserSession(r.Context(), sessionID[:], pgtype.Timestamptz{
			Time:  exp,
			Valid: true,
		}, id)

		if err != nil {
			logger.Error("Failed to set user session id", "error", err)
			http.Error(w, "Failed to verify user", http.StatusInternalServerError)
			return
		}

		err = tx.Commit(r.Context())

		if err != nil {
			logger.Error("Failed to commit session verification", "error", err)
			http.Error(w, "Failed to verify user", http.StatusInternalServerError)
			return
		}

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

func GetBasicAuthVerifyPage(w http.ResponseWriter, r *http.Request) {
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
}
