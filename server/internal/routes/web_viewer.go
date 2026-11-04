package routes

import (
	"net/http"
	"os"
)

func GetWebViewerHandler() http.Handler {
	fs := os.DirFS("./web-viewer/")

	m := http.NewServeMux()

	m.HandleFunc("/script.js", func(w http.ResponseWriter, r *http.Request) {
		http.ServeFileFS(w, r, fs, "script.js")
	})

	m.HandleFunc("/style.css", func(w http.ResponseWriter, r *http.Request) {
		http.ServeFileFS(w, r, fs, "style.css")
	})

	m.HandleFunc("/{id}", func(w http.ResponseWriter, r *http.Request) {
		http.ServeFileFS(w, r, fs, "index.html")
	})

	return m
}
