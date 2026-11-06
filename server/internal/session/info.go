package session

import "time"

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
