package session

import (
	"context"
	"crypto/rand"
	"time"

	"github.com/Dannie226/TrackNote/server/internal/queries"
	"github.com/jackc/pgx/v5/pgtype"
)

func SetSessionID(ctx context.Context, q *queries.Queries, i *SessionInfo) error {
	sessionID := make([]byte, 24)

	rand.Read(sessionID)

	exp := time.Now().Add(2 * time.Hour)

	err := q.SetUserSession(ctx, sessionID[:], pgtype.Timestamptz{
		Time:  exp,
		Valid: true,
	}, i.UserID)

	if err != nil {
		return err
	}

	i.SessionID = sessionID
	i.Expiry = exp

	return nil
}
