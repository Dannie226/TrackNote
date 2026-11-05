package routes

import (
	"crypto/rand"
	"crypto/subtle"
	"encoding/json/v2"
	"io"
	"net/http"

	"github.com/Dannie226/TrackNote/server/internal/auth"
	"github.com/Dannie226/TrackNote/server/internal/middleware"
	"golang.org/x/crypto/argon2"
)

type accountInfo struct {
	Email       string `json:"email"`
	HasPassword bool   `json:"has_password"`
}

func GetAccountInfo(w http.ResponseWriter, r *http.Request) {
	logger := middleware.GetLogger(r.Context())
	userId := middleware.GetUserID(r.Context())
	globalSel := middleware.GetGlobalSelector(r.Context())

	q, _ := middleware.GetQueries(r.Context())

	info, err := q.GetUserInfo(r.Context(), userId)

	if err != nil {
		logger.Error("Failed to get user account info", "error", err)
		w.WriteHeader(http.StatusInternalServerError)
		return
	}

	email, err := globalSel.DecryptData(info.Email, info.EmailHash)

	if err != nil {
		logger.Error("Failed to decrypt user email", "error", err)
		w.WriteHeader(http.StatusInternalServerError)
		return
	}

	acct := accountInfo{
		Email:       string(email),
		HasPassword: info.HasPassword,
	}

	err = json.MarshalWrite(w, &acct)

	if err != nil {
		logger.Error("Failed to write account info", "error", err)
	}
}

type passChangeInfo struct {
	Current string `json:"current_password"`
	New     string `json:"new_password"`
}

func ChangePassword(w http.ResponseWriter, r *http.Request) {
	logger := middleware.GetLogger(r.Context())
	userId := middleware.GetUserID(r.Context())

	q, tx := middleware.GetQueries(r.Context())

	buf, err := io.ReadAll(r.Body)

	if err != nil {
		logger.Error("Failed to read request body", "error", err)
		w.WriteHeader(http.StatusInternalServerError)
		return
	}

	i := passChangeInfo{}

	err = json.Unmarshal(buf, &i)

	if err != nil {
		logger.Error("Failed to unmarshal password change request", "error", err)
		w.WriteHeader(http.StatusInternalServerError)
		return
	}

	curInfo, err := q.GetPasswordInfo(r.Context(), userId)

	if err != nil {
		logger.Error("Failed to get current password info", "error", err)
		w.WriteHeader(http.StatusInternalServerError)
		return
	}

	hash := argon2.IDKey([]byte(i.Current), curInfo.PasswordSalt, auth.Argon2Time, auth.Argon2Mem, auth.Argon2Par, auth.Argon2KeyLen)

	if subtle.ConstantTimeCompare(hash, curInfo.PasswordHash) == 0 {
		logger.Error("Current password did not match the given password")
		w.WriteHeader(http.StatusInternalServerError)
		return
	}

	newSalt := [16]byte{}
	rand.Read(newSalt[:])

	hash = argon2.IDKey([]byte(i.New), newSalt[:], auth.Argon2Time, auth.Argon2Mem, auth.Argon2Par, auth.Argon2KeyLen)

	rows, err := q.UpdatePasswordInfo(r.Context(), hash, newSalt[:], userId)

	if err != nil {
		logger.Error("Failed to update password info", "error", err)
		w.WriteHeader(http.StatusInternalServerError)
		return
	}

	if rows != 1 {
		logger.Error("No password update occurred", "error", err)
		w.WriteHeader(http.StatusInternalServerError)
		return
	}

	err = tx.Commit(r.Context())

	if err != nil {
		logger.Error("Failed to commit password update", "error", err)
		w.WriteHeader(http.StatusInternalServerError)
		return
	}

	w.WriteHeader(http.StatusOK)
}
