package middleware

import (
	"net/http"
	"strings"
)

func MaxBytesMiddleware(standardBytes int64, uploadBytes int64, uploadWhitelist map[string]bool) Middleware {
	return func(h http.Handler) http.Handler {
		return http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
			n := standardBytes

			path := r.URL.Path

			if !strings.HasPrefix(path, "/") {
				path = "/" + path
			}

			if uploadWhitelist[r.URL.Path] {
				n = uploadBytes
			}

			r2 := *r
			r2.Body = http.MaxBytesReader(w, r.Body, n)
			h.ServeHTTP(w, &r2)
		})
	}
}
