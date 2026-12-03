package routes

import (
	"encoding/json/v2"
	"net/http"
	"time"

	"github.com/Dannie226/TrackNote/server/internal/middleware"
	"github.com/Dannie226/TrackNote/server/internal/queries"
)

type copyInfo struct {
	FileName string    `json:"file_name"`
	Owner    string    `json:"owner"`
	CopyTime time.Time `json:"copy_time"`
}

type noteInfo struct {
	FileName   string    `json:"file_name"`
	Owner      string    `json:"owner"`
	Permission string    `json:"permission"`
	IsOwner    bool      `json:"is_owner"`
	IsPublic   bool      `json:"is_public"`
	CopyInfo   *copyInfo `json:"copy_info"`
}

type accessibleNotes struct {
	Notes []noteInfo `json:"notes"`
}

func GetAccessibleNotes(w http.ResponseWriter, r *http.Request) {
	logger := middleware.GetLogger(r.Context())
	userId := middleware.GetUserID(r.Context())
	userSel := middleware.GetUserSelector(r.Context())
	globalSel := middleware.GetGlobalSelector(r.Context())

	m := middleware.GetKeyManager(r.Context())

	q, _ := middleware.GetQueries(r.Context())

	userInfo, err := q.GetUserEmail(r.Context(), userId)

	if err != nil {
		logger.Error("Failed to get user email", "error", err)
		w.WriteHeader(http.StatusInternalServerError)
		return
	}

	email, err := globalSel.DecryptData(userInfo.Email, userInfo.EmailHash)

	if err != nil {
		logger.Error("Failed to decrypt user email", "error", err)
		w.WriteHeader(http.StatusInternalServerError)
		return
	}

	ownerEmail := string(email)

	ownedFiles, err := q.GetOwnedNotes(r.Context(), userId)

	if err != nil {
		logger.Error("Failed to get owned notes", "error", err)
		w.WriteHeader(http.StatusInternalServerError)
		return
	}

	sharedFiles, err := q.GetSharedNotes(r.Context(), userId)

	if err != nil {
		logger.Error("Failed to get shared notes", "error", err)
		w.WriteHeader(http.StatusInternalServerError)
		return
	}

	notes := make([]noteInfo, len(ownedFiles)+len(sharedFiles))

	for i, f := range ownedFiles {
		fileName, err := userSel.DecryptData(f.Name, f.NameHash)

		if err != nil {
			logger.Error("Failed to decrypt file name", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		var c *copyInfo

		if f.CopiedFrom.Valid {
			nameInfo, err := q.GetNoteName(r.Context(), f.CopiedFrom.Int64)

			if err != nil {
				logger.Error("Failed to get original note name", "error", err)
				w.WriteHeader(http.StatusInternalServerError)
				return
			}

			sel, err := m.GetUserEncrypter(r.Context(), nameInfo.Owner)

			if err != nil {
				logger.Error("Failed to get owner user encrypter", "error", err)
				w.WriteHeader(http.StatusInternalServerError)
				return
			}

			emailInfo, err := q.GetUserEmail(r.Context(), nameInfo.Owner)

			if err != nil {
				logger.Error("Failed to get owner email", "error", err)
				w.WriteHeader(http.StatusInternalServerError)
				return
			}

			name, err := sel.DecryptData(nameInfo.Name, nameInfo.NameHash)

			if err != nil {
				logger.Error("Failed to decrypt original note name", "error", err)
				w.WriteHeader(http.StatusInternalServerError)
				return
			}

			email, err := globalSel.DecryptData(emailInfo.Email, emailInfo.EmailHash)

			if err != nil {
				logger.Error("Failed to decrypt original owner name", "error", err)
				w.WriteHeader(http.StatusInternalServerError)
				return
			}

			c = new(copyInfo)
			c.FileName = string(name)
			c.Owner = string(email)
			c.CopyTime = f.CopyDate.Time
		}

		notes[i] = noteInfo{
			Owner:      ownerEmail,
			FileName:   string(fileName),
			Permission: "Owner",
			IsOwner:    true,
			IsPublic:   f.Exists,
			CopyInfo:   c,
		}
	}

	for i, f := range sharedFiles {
		sel, err := m.GetUserEncrypter(r.Context(), f.ID)

		if err != nil {
			logger.Error("Failed to get shared file owner encrypter", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		fileName, err := sel.DecryptData(f.Name, f.NameHash)

		if err != nil {
			logger.Error("Failed to decrypt file name", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		userEmail, err := globalSel.DecryptData(f.Email, f.EmailHash)

		if err != nil {
			logger.Error("Failed to decrypt owner email", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		perm := ""

		switch f.Permission {
		case queries.PermissionLevelEditor:
			perm = "Editor"

		case queries.PermissionLevelViewer:
			perm = "Viewer"

		default:
			perm = "Unknown"
		}

		notes[len(ownedFiles)+i] = noteInfo{
			Owner:      string(userEmail),
			FileName:   string(fileName),
			Permission: perm,
			IsOwner:    false,
			IsPublic:   false,
		}
	}

	out := accessibleNotes{
		Notes: notes,
	}

	err = json.MarshalWrite(w, &out)

	if err != nil {
		logger.Error("Failed to write accesible notes", "error", err)
	}
}

func GetPublicID(w http.ResponseWriter, r *http.Request) {
	logger := middleware.GetLogger(r.Context())
	userId := middleware.GetUserID(r.Context())
	userSel := middleware.GetUserSelector(r.Context())

	fileName := r.PathValue("filename")

	if fileName == "" {
		logger.Error("No given filename")
		w.WriteHeader(http.StatusInternalServerError)
		return
	}

	fileHash := userSel.GetDataHash([]byte(fileName))

	q, _ := middleware.GetQueries(r.Context())

	pubId, err := q.GetPublishID(r.Context(), userId, fileHash)

	if err != nil {
		logger.Error("Failed to get public id", "error", err)
		w.WriteHeader(http.StatusInternalServerError)
		return
	}

	w.WriteHeader(http.StatusOK)
	w.Write([]byte(pubId))
}
