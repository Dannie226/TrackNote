package routes

import (
	"encoding/base64"
	"encoding/json/v2"
	"errors"
	"io"
	"net/http"
	"net/url"
	"time"

	"github.com/Dannie226/TrackNote/server/internal/keys"
	"github.com/Dannie226/TrackNote/server/internal/middleware"
	"github.com/Dannie226/TrackNote/server/internal/queries"
	"github.com/Dannie226/TrackNote/server/internal/storage"
	"github.com/jackc/pgx/v5"
	"golang.org/x/time/rate"
)

func UploadNoteFile(storage *storage.FileStore) http.HandlerFunc {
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

		fileName := r.Header.Get("x-track-note-file-name")

		if fileName == "" {
			logger.Error("No file name given")
			w.WriteHeader(http.StatusUnauthorized)
			return
		}

		fileHash := userSel.GetDataHash([]byte(fileName))

		noteId, err := q.GetNoteID(r.Context(), userId, fileHash)

		if err != nil && !errors.Is(err, pgx.ErrNoRows) {
			logger.Error("Failed to get note id", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		// If note doesn't exist, it cannot possibly be
		// collaborating
		if err == nil {
			collab, err := q.GetNoteCollab(r.Context(), noteId)

			if err != nil {
				logger.Error("Failed to get if note is collaborating", "error", err)
				w.WriteHeader(http.StatusInternalServerError)
				return
			}

			if collab {
				logger.Error("Note is being collaborated on")
				w.WriteHeader(http.StatusInternalServerError)
				return
			}
		}

		err = storage.StoreNote(r.Context(), r.Body, fileName, userId, userSel, q)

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

func UploadSharedNoteFile(storage *storage.FileStore) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		logger := middleware.GetLogger(r.Context())
		userId := middleware.GetUserID(r.Context())
		globalSel := middleware.GetGlobalSelector(r.Context())
		manager := middleware.GetKeyManager(r.Context())

		q, tx := middleware.GetQueries(r.Context())

		err := ValidateUploadToken(r, userId, q)

		if err != nil {
			logger.Error("Failed to validate upload token", "error", err)
			w.WriteHeader(http.StatusUnauthorized)
			return
		}

		fileName := r.Header.Get("x-track-note-file-name")

		if fileName == "" {
			logger.Error("No file name given")
			w.WriteHeader(http.StatusUnauthorized)
			return
		}

		owner := r.Header.Get("x-track-note-owner-email")

		if owner == "" {
			logger.Error("No Owner email given")
			w.WriteHeader(http.StatusUnauthorized)
			return
		}

		ownerEmail, err := url.PathUnescape(owner)

		if err != nil {
			logger.Error("Failed to unescape owner header", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		ownerEmailHash := globalSel.GetDataHash([]byte(ownerEmail))

		ownerId, err := q.GetUserIDByEmail(r.Context(), ownerEmailHash)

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

		nameHash := ownerSel.GetDataHash([]byte(fileName))

		noteId, err := q.GetNoteID(r.Context(), ownerId, nameHash)

		if err != nil {
			logger.Error("Failed to get shared note id", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		collab, err := q.GetNoteCollab(r.Context(), noteId)

		if err != nil {
			logger.Error("Failed to get if note is collaborating", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		if collab {
			logger.Error("Note is being collaborated on")
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		perm, err := q.GetSharePermission(r.Context(), userId, noteId)

		if err != nil {
			logger.Error("Failed to get user share permission", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		if perm != queries.PermissionLevelEditor {
			logger.Error("User does not have the proper permission level")
			w.WriteHeader(http.StatusUnauthorized)
			return
		}

		err = storage.StoreNote(r.Context(), r.Body, fileName, ownerId, ownerSel, q)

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

func GetNoteFile(storage *storage.FileStore) http.HandlerFunc {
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

		err := storage.GetNote(r.Context(), w, fileName, userId, userSel, q)

		if err != nil {
			logger.Error("Failed to read note", "error", err)
			w.WriteHeader(http.StatusInternalServerError)

			return
		}
	}
}

func GetSharedNoteFile(storage *storage.FileStore) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		logger := middleware.GetLogger(r.Context())
		userId := middleware.GetUserID(r.Context())

		globalSel := middleware.GetGlobalSelector(r.Context())
		manager := middleware.GetKeyManager(r.Context())

		q, _ := middleware.GetQueries(r.Context())

		fileName := r.PathValue("filename")

		if fileName == "" {
			logger.Error("No file name given in path")
			http.Error(w, "Failed to get shared note", http.StatusInternalServerError)
			return
		}

		ownerEmail := r.PathValue("owner")

		ownerEmailHash := globalSel.GetDataHash([]byte(ownerEmail))

		ownerId, err := q.GetUserIDByEmail(r.Context(), ownerEmailHash)

		if err != nil {
			logger.Error("Failed to get owner user id", "error", err)
			http.Error(w, "Failed to get shared note", http.StatusInternalServerError)
			return
		}

		ownerSel, err := manager.GetUserEncrypter(r.Context(), ownerId)

		if err != nil {
			logger.Error("Failed to get owner encrypter", "error", err)
			http.Error(w, "Failed to get shared note", http.StatusInternalServerError)
			return
		}

		nameHash := ownerSel.GetDataHash([]byte(fileName))

		noteId, err := q.GetNoteID(r.Context(), ownerId, nameHash)

		if err != nil {
			logger.Error("Failed to get shared note id", "error", err)
			http.Error(w, "Failed to get shared note", http.StatusInternalServerError)
			return
		}

		_, err = q.GetSharePermission(r.Context(), userId, noteId)

		if err != nil {
			logger.Error("Failed to get user share permission", "error", err)
			http.Error(w, "Failed to get shared note", http.StatusInternalServerError)
			return
		}

		err = storage.GetNote(r.Context(), w, fileName, ownerId, ownerSel, q)

		if err != nil {
			logger.Error("Failed to read note", "error", err)
			w.WriteHeader(http.StatusInternalServerError)

			return
		}
	}
}

func GetPublicNote(storage *storage.FileStore, manager *keys.KeyManager) http.HandlerFunc {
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
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		err = storage.GetNote(r.Context(), w, string(fileName), pubInfo.Owner, userEnc, q)

		if err != nil {
			logger.Error("Failed to read note", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}
	}
}

type ownCopyInfo struct {
	FileName string `json:"file_name"`
	CopyName string `json:"copy_name"`
}

func CopyOwnedNote(storage *storage.FileStore) http.HandlerFunc {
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

		info := ownCopyInfo{}

		err = json.Unmarshal(buf, &info)

		if err != nil {
			logger.Error("Failed to unmarshal copy request", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		q, tx := middleware.GetQueries(r.Context())

		err = storage.CopyNote(
			r.Context(),
			info.FileName, info.CopyName,
			userId, userSel,
			userId, userSel,
			q,
		)

		if err != nil {
			logger.Error("Failed to copy note", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		err = tx.Commit(r.Context())

		if err != nil {
			logger.Error("Failed to commit note copy", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		w.WriteHeader(http.StatusOK)
	}
}

type shareCopyInfo struct {
	FileName string `json:"file_name"`
	Owner    string `json:"owner"`
	CopyName string `json:"copy_name"`
}

func CopySharedNote(storage *storage.FileStore) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		logger := middleware.GetLogger(r.Context())
		copierId := middleware.GetUserID(r.Context())
		copierSel := middleware.GetUserSelector(r.Context())
		globalSel := middleware.GetGlobalSelector(r.Context())

		m := middleware.GetKeyManager(r.Context())

		buf, err := io.ReadAll(r.Body)

		if err != nil {
			logger.Error("Failed to read request body", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		info := shareCopyInfo{}

		err = json.Unmarshal(buf, &info)

		if err != nil {
			logger.Error("Failed to unmarshal shared copy request", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		q, tx := middleware.GetQueries(r.Context())

		emailHash := globalSel.GetDataHash([]byte(info.Owner))

		ownerId, err := q.GetUserIDByEmail(r.Context(), emailHash)

		if err != nil {
			logger.Error("Failed to get owner user id", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		ownerSel, err := m.GetUserEncrypter(r.Context(), ownerId)

		if err != nil {
			logger.Error("Failed to get owner encrypter", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		nameHash := ownerSel.GetDataHash([]byte(info.FileName))

		noteId, err := q.GetNoteID(r.Context(), ownerId, nameHash)

		if err != nil {
			logger.Error("Failed to get note id", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		// If the perm doesn't exist, then the query will
		// return no rows, and an error, so I don't actually
		// need the permissions returned, just that they are there.
		// You should be able to copy a note you only have share
		// access to.
		_, err = q.GetSharePermission(r.Context(), copierId, noteId)

		if err != nil {
			logger.Error("Failed to get note permission", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		err = storage.CopyNote(
			r.Context(),
			info.FileName, info.CopyName,
			ownerId, ownerSel,
			copierId, copierSel,
			q,
		)

		if err != nil {
			logger.Error("Failed to copy shared note", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		err = tx.Commit(r.Context())

		if err != nil {
			logger.Error("Failed to commit shared not copy", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		w.WriteHeader(http.StatusOK)
	}
}

type publicCopyInfo struct {
	PublicID string `json:"public_id"`
	CopyName string `json:"copy_name"`
}

func CopyPublicNote(storage *storage.FileStore) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		logger := middleware.GetLogger(r.Context())
		copierId := middleware.GetUserID(r.Context())
		copierSel := middleware.GetUserSelector(r.Context())
		m := middleware.GetKeyManager(r.Context())

		buf, err := io.ReadAll(r.Body)

		if err != nil {
			logger.Error("Failed to read request body", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		info := publicCopyInfo{}

		err = json.Unmarshal(buf, &info)

		if err != nil {
			logger.Error("Failed to unmarshal public share request", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		q, tx := middleware.GetQueries(r.Context())

		copyInfo, err := q.GetPublishedCopyInfo(r.Context(), info.PublicID)

		if err != nil {
			logger.Error("Failed to get published note info", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		ownerEnc, err := m.GetUserEncrypter(r.Context(), copyInfo.Owner)

		if err != nil {
			logger.Error("Failed to get owner encrypter", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		decName, err := ownerEnc.DecryptData(copyInfo.Name, copyInfo.NameHash)

		if err != nil {
			logger.Error("Failed to decrypt note name", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		err = storage.CopyNote(
			r.Context(),
			string(decName), info.CopyName,
			copyInfo.Owner, ownerEnc,
			copierId, copierSel,
			q,
		)

		if err != nil {
			logger.Error("Failed to copy note", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		err = tx.Commit(r.Context())

		if err != nil {
			logger.Error("Failed to commit copy", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		w.WriteHeader(http.StatusOK)
	}
}

type renameInfo struct {
	FileName string `json:"file_name"`
	NewName  string `json:"new_name"`
}

func RenameNoteFile(w http.ResponseWriter, r *http.Request) {
	logger := middleware.GetLogger(r.Context())
	userId := middleware.GetUserID(r.Context())
	userSel := middleware.GetUserSelector(r.Context())

	buf, err := io.ReadAll(r.Body)

	if err != nil {
		logger.Error("Failed to read request body", "error", err)
		w.WriteHeader(http.StatusInternalServerError)
		return
	}

	info := renameInfo{}

	err = json.Unmarshal(buf, &info)

	if err != nil {
		logger.Error("Failed to unmarshal rename request", "error", err)
		w.WriteHeader(http.StatusInternalServerError)
		return
	}

	q, tx := middleware.GetQueries(r.Context())

	nameHash := userSel.GetDataHash([]byte(info.FileName))

	noteId, err := q.GetNoteID(r.Context(), userId, nameHash)

	if err != nil {
		logger.Error("Failed to get note id", "error", err)
		w.WriteHeader(http.StatusInternalServerError)
		return
	}

	newName, newHash := userSel.EncryptData([]byte(info.NewName))

	err = q.SetNoteName(r.Context(), newName, newHash, noteId)

	if err != nil {
		logger.Error("Failed to update note name", "error", err)
		w.WriteHeader(http.StatusInternalServerError)
		return
	}

	err = tx.Commit(r.Context())

	if err != nil {
		logger.Error("Failed to commit name update", "error", err)
		w.WriteHeader(http.StatusInternalServerError)
		return
	}

	w.WriteHeader(http.StatusOK)
}

type deleteInfo struct {
	FileName string `json:"file_name"`
}

func DeleteNoteFile(storage *storage.FileStore) http.HandlerFunc {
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

		q, tx := middleware.GetQueries(r.Context())

		nameHash := userSel.GetDataHash([]byte(info.FileName))

		noteId, err := q.GetNoteID(r.Context(), userId, nameHash)

		if err != nil {
			logger.Error("Failed to get note id", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		collab, err := q.GetNoteCollab(r.Context(), noteId)

		if err != nil {
			logger.Error("Failed to get if note is collaborating", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		if collab {
			logger.Error("Note is being collaborated on")
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		err = storage.DeleteNote(r.Context(), info.FileName, userId, userSel, q)

		if err != nil {
			logger.Error("Failed to delete note", "error", err)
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
