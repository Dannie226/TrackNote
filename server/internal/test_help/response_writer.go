package testhelp

import (
	"bytes"
	"net/http"
)

type ResponseWriter struct {
	Headers    http.Header
	StatusCode int
	Body       bytes.Buffer
}

func NewResponseWriter() *ResponseWriter {
	return &ResponseWriter{
		Headers:    make(http.Header),
		StatusCode: 200,
	}
}

func (w *ResponseWriter) Header() http.Header {
	return w.Headers
}

func (w *ResponseWriter) Write(p []byte) (int, error) {
	return w.Body.Write(p)
}

func (w *ResponseWriter) WriteHeader(code int) {
	w.StatusCode = code
}
