package routes

import (
	"encoding/base64"
	"net/http"

	"github.com/Dannie226/TrackNote/server/internal/auth"
)

func setSessionCookie(w http.ResponseWriter, i auth.SessionInfo) {
	sessionStr := base64.RawURLEncoding.EncodeToString(i.SessionID)
	c := http.Cookie{
		Name:     "TrackNote_SessionID",
		Value:    sessionStr,
		Path:     "/",
		Expires:  i.Expiry,
		Secure:   true,
		HttpOnly: true,
		SameSite: http.SameSiteStrictMode,
	}

	http.SetCookie(w, &c)
}
