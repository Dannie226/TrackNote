package middleware

import "net/http"

func MaxBytesMiddleware(numBytes int64) Middleware {
	return func(h http.Handler) http.Handler {
		return http.MaxBytesHandler(h, numBytes)
	}
}
