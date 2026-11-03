package session

import (
	"encoding/base64"
	"net/http"
)

func SetSessionCookie(w http.ResponseWriter, i SessionInfo) {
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
