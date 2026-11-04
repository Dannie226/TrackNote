package routes

import (
	"crypto/rand"
	"encoding/base64"
	"encoding/json"
	"errors"
	"io"
	"net/http"
	"time"

	"github.com/Dannie226/TrackNote/server/internal/keys"
	"github.com/Dannie226/TrackNote/server/internal/middleware"
	"github.com/Dannie226/TrackNote/server/internal/storage"
	"golang.org/x/time/rate"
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

		if fileName == "" {
			logger.Error("No file name given in path")
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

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

func GetPublicNote(storage *storage.S3FileStore, manager *keys.KeyManager) http.HandlerFunc {
	limiter := rate.NewLimiter(rate.Every(500*time.Millisecond), 5)

	return func(w http.ResponseWriter, r *http.Request) {
		logger := middleware.GetLogger(r.Context())

		q, _ := middleware.GetQueries(r.Context())

		publicId := r.PathValue("id")

		id, err := base64.RawURLEncoding.DecodeString(publicId)

		if err != nil {
			logger.Error("Failed to decode note id", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		if len(id) != 256 {
			logger.Error("Improper public id given", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		pubInfo, err := q.GetPublishedNote(r.Context(), publicId)

		if err != nil {
			logger.Error("Failed to get published note id", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		if modHeader := r.Header.Get("If-Modified-Since"); modHeader != "" {
			modSince, err := time.Parse(http.TimeFormat, modHeader)

			if err != nil {
				logger.Error("Failed to parse modified since header", "error", err)
				w.WriteHeader(http.StatusInternalServerError)
				return
			}

			if !pubInfo.LastUpdate.After(modSince) {
				w.WriteHeader(http.StatusNotModified)
				return
			}
		}

		err = limiter.Wait(r.Context())

		if err != nil {
			logger.Error("Rate limit occurred", "error", err)
			w.WriteHeader(http.StatusTooManyRequests)
			return
		}

		userEnc, err := manager.GetUserEncrypter(r.Context(), pubInfo.Owner)

		if err != nil {
			logger.Error("Failed to get owner encrypter", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		fileName, err := userEnc.DecryptData(pubInfo.Name, pubInfo.NameHash)

		if err != nil {
			logger.Error("Failed to decrypt file name", "error", err)
		}

		written, err := storage.GetNote(r.Context(), w, string(fileName), pubInfo.Owner, userEnc, q)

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
