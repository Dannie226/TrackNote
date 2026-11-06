package routes

import (
	"crypto/rand"
	"encoding/base64"
	"encoding/json/v2"
	"io"
	"net/http"

	"github.com/Dannie226/TrackNote/server/internal/middleware"
	"github.com/Dannie226/TrackNote/server/internal/queries"
)

type shareInfo struct {
	NoteName        string `json:"note_name"`
	ShareEmail      string `json:"share_email"`
	PermissionLevel string `json:"permission_level"`
}

func ShareNote(w http.ResponseWriter, r *http.Request) {
	logger := middleware.GetLogger(r.Context())
	userId := middleware.GetUserID(r.Context())

	globalSelector := middleware.GetGlobalSelector(r.Context())
	userSelector := middleware.GetUserSelector(r.Context())

	data, err := io.ReadAll(r.Body)

	if err != nil {
		logger.Error("Failed to read share request", "error", err)
		http.Error(w, "Failed to share note", http.StatusInternalServerError)
		return
	}

	info := shareInfo{}

	if err := json.Unmarshal(data, &info); err != nil {
		logger.Error("Failed to unmarshal share request", "error", err)
		http.Error(w, "Failed to share note", http.StatusInternalServerError)
		return
	}

	q, tx := middleware.GetQueries(r.Context())

	noteHash := userSelector.GetDataHash([]byte(info.NoteName))
	shareEmailHash := globalSelector.GetDataHash([]byte(info.ShareEmail))

	noteId, err := q.GetNoteID(r.Context(), userId, noteHash)

	if err != nil {
		logger.Error("Failed to get share note id", "error", err)
		http.Error(w, "Failed to share note", http.StatusInternalServerError)
		return
	}

	shareId, err := q.GetUserIDByEmail(r.Context(), shareEmailHash)

	if err != nil {
		logger.Error("Failed to get share user id", "error", err)
		http.Error(w, "Failed to share note", http.StatusInternalServerError)
		return
	}

	var s queries.PermissionLevel

	switch info.PermissionLevel {
	case "Viewer":
		s = queries.PermissionLevelViewer

	case "Editor":
		s = queries.PermissionLevelEditor

	default:
		logger.Error("Unknown permission level", "level", info.PermissionLevel)
		http.Error(w, "Failed to share note", http.StatusInternalServerError)
		return
	}

	err = q.AddNoteSharedWith(r.Context(), noteId, shareId, s)

	if err != nil {
		logger.Error("Failed to add user as having note shared", "error", err)
		http.Error(w, "Failed to share note", http.StatusInternalServerError)
		return
	}

	err = tx.Commit(r.Context())

	if err != nil {
		logger.Error("Failed to commit share", "error", err)
		http.Error(w, "Failed to share note", http.StatusInternalServerError)
		return
	}

	w.WriteHeader(http.StatusOK)
}

func UpdateNoteSharePermission(w http.ResponseWriter, r *http.Request) {
	logger := middleware.GetLogger(r.Context())
	userId := middleware.GetUserID(r.Context())

	globalSelector := middleware.GetGlobalSelector(r.Context())
	userSelector := middleware.GetUserSelector(r.Context())

	data, err := io.ReadAll(r.Body)

	if err != nil {
		logger.Error("Failed to read share update request", "error", err)
		http.Error(w, "Failed to update share information", http.StatusInternalServerError)
		return
	}

	info := shareInfo{}

	if err := json.Unmarshal(data, &info); err != nil {
		logger.Error("Failed to unmarshal share update request", "error", err)
		http.Error(w, "Failed to update share information", http.StatusInternalServerError)
		return
	}

	q, tx := middleware.GetQueries(r.Context())

	noteHash := userSelector.GetDataHash([]byte(info.NoteName))
	shareEmailHash := globalSelector.GetDataHash([]byte(info.ShareEmail))

	noteId, err := q.GetNoteID(r.Context(), userId, noteHash)

	if err != nil {
		logger.Error("Failed to get share note id", "error", err)
		http.Error(w, "Failed to update share information", http.StatusInternalServerError)
		return
	}

	shareId, err := q.GetUserIDByEmail(r.Context(), shareEmailHash)

	if err != nil {
		logger.Error("Failed to get share user id", "error", err)
		http.Error(w, "Failed to update share information", http.StatusInternalServerError)
		return
	}

	var s queries.PermissionLevel

	switch info.PermissionLevel {
	case "Viewer":
		s = queries.PermissionLevelViewer

	case "Editor":
		s = queries.PermissionLevelEditor

	default:
		logger.Error("Unknown permission level", "level", info.PermissionLevel)
		http.Error(w, "Failed to update share information", http.StatusInternalServerError)
		return
	}

	rows, err := q.UpdateSharePermission(r.Context(), s, shareId, noteId)

	if err != nil {
		logger.Error("Failed to update user shared information", "error", err)
		http.Error(w, "Failed to update share information", http.StatusInternalServerError)
		return
	}

	if rows != 1 {
		logger.Error("No Rows were updated", "error", err)
		http.Error(w, "Failed to update share information", http.StatusInternalServerError)
		return
	}

	err = tx.Commit(r.Context())

	if err != nil {
		logger.Error("Failed to commit share", "error", err)
		http.Error(w, "Failed to share note", http.StatusInternalServerError)
		return
	}

	w.WriteHeader(http.StatusOK)
}

type sharedWithInfo struct {
	Email      string `json:"email"`
	Permission string `json:"permission"`
}

type sharedWithResponse struct {
	People []sharedWithInfo `json:"people"`
}

func GetNoteSharedWith(w http.ResponseWriter, r *http.Request) {
	logger := middleware.GetLogger(r.Context())
	userId := middleware.GetUserID(r.Context())
	userSel := middleware.GetUserSelector(r.Context())
	globalSel := middleware.GetGlobalSelector(r.Context())

	fileName := r.PathValue("filename")

	if fileName == "" {
		logger.Error("No file name given")
		w.WriteHeader(http.StatusInternalServerError)
		return
	}

	q, _ := middleware.GetQueries(r.Context())

	fileHash := userSel.GetDataHash([]byte(fileName))

	noteID, err := q.GetNoteID(r.Context(), userId, fileHash)

	if err != nil {
		logger.Error("Failed to get note id", "error", err)
		w.WriteHeader(http.StatusInternalServerError)
		return
	}

	shares, err := q.GetSharedWith(r.Context(), noteID)

	if err != nil {
		logger.Error("Failed to get shares", "error", err)
		w.WriteHeader(http.StatusInternalServerError)
		return
	}

	out := sharedWithResponse{
		People: make([]sharedWithInfo, len(shares)),
	}

	for i, s := range shares {
		email, err := globalSel.DecryptData(s.Email, s.EmailHash)

		if err != nil {
			logger.Error("Failed to decrypt email", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		perm := "Unknown"

		switch s.Permission {
		case queries.PermissionLevelEditor:
			perm = "Editor"

		case queries.PermissionLevelViewer:
			perm = "Viewer"
		}

		out.People[i] = sharedWithInfo{
			Email:      string(email),
			Permission: perm,
		}
	}

	err = json.MarshalWrite(w, &out)

	if err != nil {
		logger.Error("Failed to write json output", "error", err)
	}
}

type unshareInfo struct {
	NoteName   string `json:"note_name"`
	ShareEmail string `json:"share_email"`
}

func UnshareNote(w http.ResponseWriter, r *http.Request) {
	logger := middleware.GetLogger(r.Context())
	userId := middleware.GetUserID(r.Context())

	globalSelector := middleware.GetGlobalSelector(r.Context())
	userSelector := middleware.GetUserSelector(r.Context())

	data, err := io.ReadAll(r.Body)

	if err != nil {
		logger.Error("Failed to read unshare request", "error", err)
		http.Error(w, "Failed to unshare note", http.StatusInternalServerError)
		return
	}

	info := unshareInfo{}

	if err := json.Unmarshal(data, &info); err != nil {
		logger.Error("Failed to unmarshal unshare request", "error", err)
		http.Error(w, "Failed to unshare note", http.StatusInternalServerError)
		return
	}

	q, tx := middleware.GetQueries(r.Context())

	noteHash := userSelector.GetDataHash([]byte(info.NoteName))
	shareEmailHash := globalSelector.GetDataHash([]byte(info.ShareEmail))

	noteId, err := q.GetNoteID(r.Context(), userId, noteHash)

	if err != nil {
		logger.Error("Failed to get unshare note id", "error", err)
		http.Error(w, "Failed to unshare note", http.StatusInternalServerError)
		return
	}

	shareId, err := q.GetUserIDByEmail(r.Context(), shareEmailHash)

	if err != nil {
		logger.Error("Failed to get unshare user id", "error", err)
		http.Error(w, "Failed to unshare note", http.StatusInternalServerError)
		return
	}

	err = q.RemoveNoteSharedWith(r.Context(), noteId, shareId)

	if err != nil {
		logger.Error("Failed to remove user as having note shared", "error", err)
		http.Error(w, "Failed to unshare note", http.StatusInternalServerError)
		return
	}

	err = tx.Commit(r.Context())

	if err != nil {
		logger.Error("Failed to commit unshare", "error", err)
		http.Error(w, "Failed to unshare note", http.StatusInternalServerError)
		return
	}

	w.WriteHeader(http.StatusOK)
}

type publishInfo struct {
	NoteName string `json:"note_name"`
}

func PublishNote(w http.ResponseWriter, r *http.Request) {
	logger := middleware.GetLogger(r.Context())
	userId := middleware.GetUserID(r.Context())

	userSelector := middleware.GetUserSelector(r.Context())

	data, err := io.ReadAll(r.Body)

	if err != nil {
		logger.Error("Failed to read publish request", "error", err)
		http.Error(w, "Failed to publish note", http.StatusInternalServerError)
		return
	}

	info := publishInfo{}

	if err := json.Unmarshal(data, &info); err != nil {
		logger.Error("Failed to unmarshal publish request", "error", err)
		http.Error(w, "Failed to publish note", http.StatusInternalServerError)
		return
	}

	q, tx := middleware.GetQueries(r.Context())

	noteHash := userSelector.GetDataHash([]byte(info.NoteName))

	noteId, err := q.GetNoteID(r.Context(), userId, noteHash)

	if err != nil {
		logger.Error("Failed to get publish note id", "error", err)
		http.Error(w, "Failed to publish note", http.StatusInternalServerError)
		return
	}

	pubId := [256]byte{}

	rand.Read(pubId[:])

	err = q.PublishNote(r.Context(), noteId, base64.RawURLEncoding.EncodeToString(pubId[:]))

	if err != nil {
		logger.Error("Failed to make note public", "error", err)
		http.Error(w, "Failed to publish note", http.StatusInternalServerError)
		return
	}

	err = tx.Commit(r.Context())

	if err != nil {
		logger.Error("Failed to commit publish", "error", err)
		http.Error(w, "Failed to publish note", http.StatusInternalServerError)
		return
	}

	w.WriteHeader(http.StatusOK)
}

type unpublishInfo struct {
	NoteName string `json:"note_name"`
}

func UnpublishNote(w http.ResponseWriter, r *http.Request) {
	logger := middleware.GetLogger(r.Context())
	userId := middleware.GetUserID(r.Context())

	userSelector := middleware.GetUserSelector(r.Context())

	data, err := io.ReadAll(r.Body)

	if err != nil {
		logger.Error("Failed to read unpublish request", "error", err)
		http.Error(w, "Failed to unpublish note", http.StatusInternalServerError)
		return
	}

	info := unpublishInfo{}

	if err := json.Unmarshal(data, &info); err != nil {
		logger.Error("Failed to unmarshal unpublish request", "error", err)
		http.Error(w, "Failed to unpublish note", http.StatusInternalServerError)
		return
	}

	q, tx := middleware.GetQueries(r.Context())

	noteHash := userSelector.GetDataHash([]byte(info.NoteName))

	noteId, err := q.GetNoteID(r.Context(), userId, noteHash)

	if err != nil {
		logger.Error("Failed to get unpublish note id", "error", err)
		http.Error(w, "Failed to unpublish note", http.StatusInternalServerError)
		return
	}

	rows, err := q.UnpublishNote(r.Context(), noteId)

	if err != nil {
		logger.Error("Failed to unpublish note", "error", err)
		http.Error(w, "Failed to unpublish note", http.StatusInternalServerError)
		return
	}

	if rows != 1 {
		logger.Error("Note was unpublished")
		http.Error(w, "Failed to unpublish note", http.StatusInternalServerError)
		return
	}

	err = tx.Commit(r.Context())

	if err != nil {
		logger.Error("Failed to commit unpublish", "error", err)
		http.Error(w, "Failed to unpublish note", http.StatusInternalServerError)
		return
	}

	w.WriteHeader(http.StatusOK)
}
