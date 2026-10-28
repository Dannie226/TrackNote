package middleware

import (
	"net/http"
	"slices"
)

type Middleware func(http.Handler) http.Handler

// Takes a middleware stack and applies it to the given handler
// Middleware should take in a handler and return a new handler
// that applies the middleware and calls the given handler
// This function sets up middleware such that the first handler
// listed is the first handler that gets run on a request (i.e. it
// applies the middleware to the handler in the reverse order it
// recieves them in, so the first middleware gets called first)
func StackMiddleware(handler http.Handler, middleware ...Middleware) http.Handler {

	h := handler

	for _, m := range slices.Backward(middleware) {
		h = m(h)
	}

	return h
}
