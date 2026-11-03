package auth

import (
	"context"
	"errors"
	"time"

	"github.com/Dannie226/TrackNote/server/internal/queries"
)

var ErrAuthenticationFailed error = errors.New("Authentication Failed")
var ErrIncorrectInfo error = errors.New("Incorrect extra info type")
var ErrAlreadyExists error = errors.New("User already exists")

// Session information that gets returned from authenticate user.
// UserID will always be populated.
// SessionID and Expiry will always be populated by AuthenticateUser.
// They might not be populated by CreateUser depending on if more
// verification needs to happen after user creation or not.
type SessionInfo struct {
	UserID    int64
	SessionID []byte
	Expiry    time.Time
}

type Authenticator interface {
	// Authenticates a user using the given info and returns the
	// session information of the user
	// Extra info is dependent on the specific authenticator that
	// is used, and is the same as CreateUser.
	AuthenticateUser(ctx context.Context, q *queries.Queries, extraInfo any) (SessionInfo, error)

	// Creates a user using the given info and returns the session
	// information of the user
	// Creates the authentication info for the given user id.
	// Extra info is dependent on the specific authenticator that
	// is used, and is the same as AuthenticateUser.
	CreateUser(ctx context.Context, q *queries.Queries, extraInfo any) (SessionInfo, error)
}
