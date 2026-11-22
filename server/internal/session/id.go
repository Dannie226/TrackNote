package session

import (
	"context"
	"crypto/rand"
	"time"

	"github.com/Dannie226/TrackNote/server/internal/queries"
)

func SetSessionID(ctx context.Context, q *queries.Queries, i *SessionInfo) error {
	sessionID := make([]byte, 24)

	rand.Read(sessionID)

	exp := time.Now().Add(2 * time.Hour)

	err := q.SetUserSession(ctx, i.UserID, sessionID[:], exp)

	if err != nil {
		return err
	}

	i.SessionID = sessionID
	i.Expiry = exp

	return nil
}
