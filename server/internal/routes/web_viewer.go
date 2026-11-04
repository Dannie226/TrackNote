package routes

import (
	"net/http"
	"os"
)

func GetWebViewerHandler() http.Handler {
	fs := os.DirFS("./web-viewer/")

	return http.FileServerFS(fs)
}
