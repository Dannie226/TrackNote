package routes

import (
	"encoding/base64"
	"encoding/json/v2"
	"io"
	"net/http"
	"strings"

	"github.com/Dannie226/TrackNote/server/internal/middleware"
	"github.com/Dannie226/TrackNote/server/internal/storage"
)

func UploadPlugin(storage *storage.S3FileStore) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		logger := middleware.GetLogger(r.Context())
		userId := middleware.GetUserID(r.Context())
		userSel := middleware.GetUserSelector(r.Context())

		q, tx := middleware.GetQueries(r.Context())

		err := ValidateUploadToken(r, userId, q)

		if err != nil {
			logger.Error("Failed to validate upload token", "error", err)
			w.WriteHeader(http.StatusUnauthorized)
			return
		}

		pluginName := r.Header.Get("x-track-note-plugin-name")

		if pluginName == "" {
			logger.Error("No plugin name given")
			w.WriteHeader(http.StatusUnauthorized)
			return
		}

		description := r.Header.Get("x-track-note-plugin-description")

		err = storage.StorePlugin(r.Context(), r.Body, pluginName, description, userId, userSel, q)

		if err != nil {
			logger.Error("Failed to store plugin", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		err = tx.Commit(r.Context())

		if err != nil {
			logger.Error("Failed to commit plugin storage", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		w.WriteHeader(http.StatusOK)
	}
}

func GetPlugin(storage *storage.S3FileStore) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		logger := middleware.GetLogger(r.Context())
		globalSel := middleware.GetGlobalSelector(r.Context())
		manager := middleware.GetKeyManager(r.Context())

		q, _ := middleware.GetQueries(r.Context())

		pluginName := r.PathValue("pluginname")

		if pluginName == "" {
			logger.Error("No plugin name given in path")
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		owner := r.PathValue("owner")

		if owner == "" {
			logger.Error("No owner name given in path")
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		ownerHash := globalSel.GetDataHash([]byte(owner))

		ownerId, err := q.GetUserIDByEmail(r.Context(), ownerHash)

		if err != nil {
			logger.Error("Failed to get owner user id", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		ownerSel, err := manager.GetUserEncrypter(r.Context(), ownerId)

		if err != nil {
			logger.Error("Failed to get owner encrypter", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		checksum, err := q.GetPluginChecksum(r.Context(), ownerId, pluginName)

		if err != nil {
			logger.Error("Failed to get plugin checksum", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		w.Header().Add("x-track-note-plugin-checksum", base64.RawURLEncoding.EncodeToString(checksum))

		written, err := storage.GetPlugin(r.Context(), w, pluginName, ownerId, ownerSel, q)

		if err != nil {
			logger.Error("Failed to read note", "error", err)

			if !written {
				w.WriteHeader(http.StatusInternalServerError)
			}

			return
		}
	}
}

type deletePluginInfo struct {
	PluginName string `json:"plugin_name"`
}

func DeletePlugin(storage *storage.S3FileStore) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		logger := middleware.GetLogger(r.Context())
		userId := middleware.GetUserID(r.Context())
		userSel := middleware.GetUserSelector(r.Context())

		buf, err := io.ReadAll(r.Body)

		if err != nil {
			logger.Error("Failed to read request body", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		info := deletePluginInfo{}

		if err := json.Unmarshal(buf, &info); err != nil {
			logger.Error("Failed to read delete info", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		q, tx := middleware.GetQueries(r.Context())

		err = storage.DeletePlugin(r.Context(), info.PluginName, userId, userSel, q)

		if err != nil {
			logger.Error("Failed to delete plugin", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		err = tx.Commit(r.Context())

		if err != nil {
			logger.Error("Failed to commit deletion", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		w.WriteHeader(http.StatusOK)
	}
}

type pluginInfo struct {
	OwnerEmail  string `json:"owner_email"`
	PluginName  string `json:"name"`
	Description string `json:"description"`
}

type plugins struct {
	Plugins []pluginInfo `json:"plugins"`
}

func ListPlugins(w http.ResponseWriter, r *http.Request) {
	logger := middleware.GetLogger(r.Context())
	globalSel := middleware.GetGlobalSelector(r.Context())

	searchString := r.PathValue("searchstring")

	q, _ := middleware.GetQueries(r.Context())

	ss := strings.Builder{}

	for _, c := range searchString {
		switch c {
		case '\\', '%', '_':
			ss.WriteRune('\\')
			ss.WriteRune(c)

		case ' ':
			ss.WriteRune('%')

		default:
			ss.WriteRune(c)
		}
	}

	dbPlugins, err := q.GetPlugins(r.Context(), ss.String())

	if err != nil {
		logger.Error("Failed to get plugins matching the search string", "error", err)
		w.WriteHeader(http.StatusInternalServerError)
		return
	}

	outPlugins := plugins{
		Plugins: make([]pluginInfo, len(dbPlugins)),
	}

	for i, p := range dbPlugins {
		email, err := globalSel.DecryptData(p.OwnerEmail, p.OwnerEmailHash)

		if err != nil {
			logger.Error("Failed to decrypt owner email", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		outPlugins.Plugins[i] = pluginInfo{
			OwnerEmail:  string(email),
			Description: p.Description,
			PluginName:  p.Name,
		}
	}

	json.MarshalWrite(w, &outPlugins)

}
