package middleware

import (
	"encoding/base64"
	"log/slog"
	"net/http"
	"strings"
	"time"

	"github.com/Dannie226/TrackNote/server/internal/keys"
	"github.com/Dannie226/TrackNote/server/internal/queries"
	"github.com/jackc/pgx/v5/pgtype"
)

// Authenticates all routes not set in the whitelist.
// The whitelist is a list of prefixes to whitelist.
// Must have the SQL middleware ahead of this one so that way
// the middleware can authenticate the session id
func AuthMiddleware(whitelist []string, userSelector *keys.SelectingEncrypter, manager *keys.KeyManager) Middleware {
	logger := slog.Default().WithGroup("Authentication")

	return func(h http.Handler) http.Handler {
		return http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
			path := r.URL.Path

			if !strings.HasPrefix(path, "/") {
				path = "/" + path
			}

			newCtx := AddKeyManager(r.Context(), manager)

			for _, p := range whitelist {
				if strings.HasPrefix(path, p) {
					h.ServeHTTP(w, r.WithContext(newCtx))
					return
				}
			}

			idCookie, err := r.Cookie("TrackNote_SessionID")

			if err != nil {
				logger.Error("Failed to get session id cookie")
				w.WriteHeader(http.StatusUnauthorized)
				return
			}

			sessionID, err := base64.URLEncoding.DecodeString(idCookie.Value)

			if err != nil {
				logger.Error("Failed to decode session id cookie", "error", err)
				w.WriteHeader(http.StatusUnauthorized)
				return
			}

			q, _ := GetQueries(r.Context())

			id, err := q.ValidateUserSession(r.Context(), sessionID)

			if err != nil {
				logger.Error("Given session id is invalid", "error", err, "session id", idCookie)
				w.WriteHeader(http.StatusUnauthorized)
				return
			}

			poolQueries := queries.New(GetPool(r.Context()))
			err = poolQueries.ResetSessionExpiry(r.Context(), pgtype.Timestamptz{
				Time:  time.Now().Add(2 * time.Hour),
				Valid: true,
			}, id)

			if err != nil {
				logger.Error("Failed to reset session expiry", "error", err)
				w.WriteHeader(http.StatusInternalServerError)
				return
			}

			sel, err := manager.GetUserEncrypter(r.Context(), id)

			if err != nil {
				logger.Error("Failed to get user encrypter", "error", err)
				w.WriteHeader(http.StatusInternalServerError)
				return
			}

			info := &AuthInfo{
				UserId:         id,
				GlobalSelector: userSelector,
				UserSelector:   sel,
				Manager:        manager,
			}

			r2 := r.WithContext(AddAuthInfo(newCtx, info))

			h.ServeHTTP(w, r2)
		})
	}
}
