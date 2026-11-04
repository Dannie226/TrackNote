package routes

import (
	"crypto/rand"
	"encoding/base64"
	"fmt"
	"net/http"
	"time"

	"github.com/Dannie226/TrackNote/server/internal/middleware"
	"github.com/Dannie226/TrackNote/server/internal/queries"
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

func ValidateUploadToken(r *http.Request, userId int64, q *queries.Queries) error {
	token := r.Header.Get("x-track-note-upload-token")

	if token == "" {
		return fmt.Errorf("No token given")
	}

	decToken, err := base64.RawURLEncoding.DecodeString(token)

	if err != nil {
		return fmt.Errorf("Failed to decode token: %w", err)
	}

	tokenId, err := q.GetUploadTokenId(r.Context(), decToken, userId, time.Now())

	if err != nil {
		return fmt.Errorf("Failed to get token id: %w", err)
	}

	err = q.DeleteUploadToken(r.Context(), tokenId)

	if err != nil {
		return fmt.Errorf("Failed to delete upload token: %w", err)
	}

	return nil
}
