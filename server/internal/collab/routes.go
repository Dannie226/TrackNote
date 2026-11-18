package collab

import (
	"encoding/json/v2"
	"io"
	"net/http"

	"github.com/Dannie226/TrackNote/server/internal/middleware"
)

type pauseInfo struct {
	FileName string `json:"file_name"`
}

func PauseNoteUpdates(h *CollabHub) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		logger := middleware.GetLogger(r.Context())
		userId := middleware.GetUserID(r.Context())
		userSel := middleware.GetUserSelector(r.Context())

		data, err := io.ReadAll(r.Body)

		if err != nil {
			logger.Error("Failed to read request body", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		info := pauseInfo{}

		err = json.Unmarshal(data, &info)

		if err != nil {
			logger.Error("Failed to unmarshal pause request", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		q, _ := middleware.GetQueries(r.Context())

		nameHash := userSel.GetDataHash([]byte(info.FileName))

		noteId, err := q.GetNoteID(r.Context(), userId, nameHash)

		if err != nil {
			logger.Error("Failed to get note id", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		err = h.PauseUpdates(noteId)

		if err != nil {
			logger.Error("Failed to pause note updates", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		w.WriteHeader(http.StatusOK)
	}
}

type resumeInfo struct {
	FileName string `json:"file_name"`
}

func ResumeNoteUpdates(h *CollabHub) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		logger := middleware.GetLogger(r.Context())
		userId := middleware.GetUserID(r.Context())
		userSel := middleware.GetUserSelector(r.Context())

		data, err := io.ReadAll(r.Body)

		if err != nil {
			logger.Error("Failed to read request body", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		info := resumeInfo{}

		err = json.Unmarshal(data, &info)

		if err != nil {
			logger.Error("Failed to unmarshal unpause request", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		q, _ := middleware.GetQueries(r.Context())

		nameHash := userSel.GetDataHash([]byte(info.FileName))

		noteId, err := q.GetNoteID(r.Context(), userId, nameHash)

		if err != nil {
			logger.Error("Failed to get note id", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		err = h.ResumeUpdates(noteId)

		if err != nil {
			logger.Error("Failed to pause note updates", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		w.WriteHeader(http.StatusOK)
	}
}

type collabStartInfo struct {
	FileName string `json:"file_name"`
}

func StartCollaboration(h *CollabHub) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		logger := middleware.GetLogger(r.Context())
		userId := middleware.GetUserID(r.Context())
		userSel := middleware.GetUserSelector(r.Context())

		data, err := io.ReadAll(r.Body)

		if err != nil {
			logger.Error("Failed to read request body", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		info := collabStartInfo{}

		err = json.Unmarshal(data, &info)

		if err != nil {
			logger.Error("Failed to unmarshal collaboration start request", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		q, _ := middleware.GetQueries(r.Context())

		nameHash := userSel.GetDataHash([]byte(info.FileName))

		noteId, err := q.GetNoteID(r.Context(), userId, nameHash)

		if err != nil {
			logger.Error("Failed to get note id", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		err = h.StartCollab(noteId)

		if err != nil {
			logger.Error("Failed to pause note updates", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		w.WriteHeader(http.StatusOK)
	}
}

type collabEndInfo struct {
	FileName string `json:"file_name"`
}

func EndCollaboration(h *CollabHub) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		logger := middleware.GetLogger(r.Context())
		userId := middleware.GetUserID(r.Context())
		userSel := middleware.GetUserSelector(r.Context())

		data, err := io.ReadAll(r.Body)

		if err != nil {
			logger.Error("Failed to read request body", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		info := collabEndInfo{}

		err = json.Unmarshal(data, &info)

		if err != nil {
			logger.Error("Failed to unmarshal collaboration start request", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		q, _ := middleware.GetQueries(r.Context())

		nameHash := userSel.GetDataHash([]byte(info.FileName))

		noteId, err := q.GetNoteID(r.Context(), userId, nameHash)

		if err != nil {
			logger.Error("Failed to get note id", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		err = h.EndCollab(noteId)

		if err != nil {
			logger.Error("Failed to pause note updates", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		w.WriteHeader(http.StatusOK)
	}
}

type collabJoinInfo struct {
	FileName string `json:"file_name"`
	Owner    string `json:"owner"`
}

func JoinCollaboration(h *CollabHub) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		logger := middleware.GetLogger(r.Context())
		userId := middleware.GetUserID(r.Context())
		userSel := middleware.GetUserSelector(r.Context())

		data, err := io.ReadAll(r.Body)

		if err != nil {
			logger.Error("Failed to read request body", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		info := collabEndInfo{}

		err = json.Unmarshal(data, &info)

		if err != nil {
			logger.Error("Failed to unmarshal collaboration start request", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		q, _ := middleware.GetQueries(r.Context())

		nameHash := userSel.GetDataHash([]byte(info.FileName))

		noteId, err := q.GetNoteID(r.Context(), userId, nameHash)

		if err != nil {
			logger.Error("Failed to get note id", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		err = h.EndCollab(noteId)

		if err != nil {
			logger.Error("Failed to pause note updates", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		w.WriteHeader(http.StatusOK)
	}
}

func GetCollaborationUpdates() {}
