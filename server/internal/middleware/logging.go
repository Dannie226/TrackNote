package middleware

import (
	"log/slog"
	"net/http"
	"sync/atomic"
	"time"
)

var requestID atomic.Uint64 = atomic.Uint64{}

type statusResponseWriter struct {
	w             http.ResponseWriter
	f             http.Flusher
	writtenHeader bool
	statusCode    int
}

func (w *statusResponseWriter) Unwrap() http.ResponseWriter {
	return w.w
}

func (w *statusResponseWriter) Header() http.Header {
	if w.writtenHeader {
		slog.Warn("Response writer has already written the header. Modifying the given object will do nothing to the response")
	}

	return w.w.Header()
}

func (w *statusResponseWriter) WriteHeader(code int) {
	if w.writtenHeader {
		slog.Warn("WriteHeader has already been called")
		return
	}

	w.w.WriteHeader(code)
	w.writtenHeader = true
	w.statusCode = code
}

func (w *statusResponseWriter) Write(p []byte) (int, error) {
	if !w.writtenHeader {
		w.WriteHeader(http.StatusOK)
	}

	return w.w.Write(p)
}

func (w *statusResponseWriter) Flush() {
	if w.f != nil {
		w.f.Flush()
	}

	return
}

func LoggingMiddleware(h http.Handler) http.Handler {
	return http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		reqID := requestID.Add(1)

		logger := slog.Default().With("request id", reqID, "path", r.URL.Path)

		r2 := r.WithContext(AddLogger(r.Context(), logger))
		f, _ := w.(http.Flusher)
		w2 := statusResponseWriter{
			w:             w,
			f:             f,
			writtenHeader: false,
			statusCode:    200,
		}

		start := time.Now()

		h.ServeHTTP(&w2, r2)

		diff := time.Now().Sub(start)

		if 400 <= w2.statusCode && w2.statusCode < 600 {
			logger.Error("Request Failed", "status code", w2.statusCode, "duration", diff.String())
		} else {
			logger.Info("Responsed to request", "status code", w2.statusCode, "duration", diff.String())
		}
	})
}
