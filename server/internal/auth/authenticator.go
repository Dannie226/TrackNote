package auth

import (
	"context"
	"errors"

	"github.com/Dannie226/TrackNote/server/internal/queries"
	"github.com/Dannie226/TrackNote/server/internal/session"
)

var ErrAuthenticationFailed error = errors.New("Authentication Failed")
var ErrIncorrectInfo error = errors.New("Incorrect extra info type")
var ErrAlreadyExists error = errors.New("User already exists")

type Authenticator interface {
	// Authenticates a user using the given info and returns the
	// session information of the user
	// Extra info is dependent on the specific authenticator that
	// is used, and is the same as CreateUser.
	AuthenticateUser(ctx context.Context, q *queries.Queries, extraInfo any) (session.SessionInfo, error)

	// Creates a user using the given info and returns the session
	// information of the user
	// Creates the authentication info for the given user id.
	// Extra info is dependent on the specific authenticator that
	// is used, and is the same as AuthenticateUser.
	CreateUser(ctx context.Context, q *queries.Queries, extraInfo any) (session.SessionInfo, error)
}
