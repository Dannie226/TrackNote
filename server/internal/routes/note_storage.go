package routes

import (
	"crypto/rand"
	"encoding/base64"
	"encoding/json"
	"io"
	"net/http"
	"time"

	"github.com/Dannie226/TrackNote/server/internal/middleware"
	"github.com/Dannie226/TrackNote/server/internal/storage"
)

func CreateUploadToken(w http.ResponseWriter, r *http.Request) {
	logger := middleware.GetLogger(r.Context())
	userId := middleware.GetUserID(r.Context())

	q, tx := middleware.GetQueries(r.Context())

	token := [256]byte{}
	rand.Read(token[:])

	err := q.CreateUploadToken(r.Context(), token[:], userId, time.Now().Add(5*time.Minute))

	if err != nil {
		logger.Error("Failed to create upload token", "error", err)
		w.WriteHeader(http.StatusInternalServerError)
		return
	}

	err = tx.Commit(r.Context())

	if err != nil {
		logger.Error("Failed to commit token transaction", "error", err)
		w.WriteHeader(http.StatusInternalServerError)
		return
	}

	w.WriteHeader(http.StatusOK)
	w.Write(base64.RawURLEncoding.AppendEncode(nil, token[:]))
}

func UploadNoteFile(storage *storage.S3FileStore) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		logger := middleware.GetLogger(r.Context())
		userId := middleware.GetUserID(r.Context())
		userSel := middleware.GetUserSelector(r.Context())

		q, tx := middleware.GetQueries(r.Context())

		token := r.Header.Get("x-track-note-upload-token")

		if token == "" {
			logger.Error("No upload token found")
			w.WriteHeader(http.StatusUnauthorized)
			return
		}

		decToken, err := base64.RawURLEncoding.DecodeString(token)

		if err != nil {
			logger.Error("Failed to decode upload token", "error", err)
			w.WriteHeader(http.StatusUnauthorized)
			return
		}

		fileName := r.Header.Get("x-track-note-file-name")

		if fileName == "" {
			logger.Error("No file name given")
			w.WriteHeader(http.StatusUnauthorized)
			return
		}

		tokenId, err := q.GetUploadTokenId(r.Context(), decToken, userId, time.Now())

		if err != nil {
			logger.Error("Failed to get token id", "error", err)
			w.WriteHeader(http.StatusUnauthorized)
			return
		}

		err = q.DeleteUploadToken(r.Context(), tokenId)

		if err != nil {
			logger.Error("Failed to delete token id", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		err = storage.StoreFile(r.Context(), r.Body, fileName, userId, userSel, q)

		if err != nil {
			logger.Error("Failed to store note", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		err = tx.Commit(r.Context())

		if err != nil {
			logger.Error("Failed to commit file storage", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		w.WriteHeader(http.StatusOK)
	}
}

func GetNoteFile(storage *storage.S3FileStore) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		logger := middleware.GetLogger(r.Context())
		userId := middleware.GetUserID(r.Context())
		userSel := middleware.GetUserSelector(r.Context())

		q, _ := middleware.GetQueries(r.Context())

		fileName := r.PathValue("filename")

		written, err := storage.GetNote(r.Context(), w, fileName, userId, userSel, q)

		if err != nil {
			logger.Error("Failed to read note", "error", err)

			if !written {
				w.WriteHeader(http.StatusInternalServerError)
			}

			return
		}
	}
}

type deleteInfo struct {
	FileName string `json:"file_name"`
}

func DeleteNoteFile(storage *storage.S3FileStore) http.HandlerFunc {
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

		info := deleteInfo{}

		if err := json.Unmarshal(buf, &info); err != nil {
			logger.Error("Failed to read delete info", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		q, _ := middleware.GetQueries(r.Context())

		err = storage.DeleteNote(r.Context(), info.FileName, userId, userSel, q)

		if err != nil {
			logger.Error("Failed to read note", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		w.WriteHeader(http.StatusOK)
	}
}
