package routes

import (
	"encoding/json"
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
		logger.Error("Failed to unmarshal share request", "error", err)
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
