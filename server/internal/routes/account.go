package routes

import (
	"context"
	"crypto/rand"
	"crypto/subtle"
	"encoding/base64"
	"encoding/json/v2"
	"errors"
	"fmt"
	"io"
	"net/http"
	"time"

	"github.com/Dannie226/TrackNote/server/internal/auth"
	"github.com/Dannie226/TrackNote/server/internal/email"
	"github.com/Dannie226/TrackNote/server/internal/middleware"
	"github.com/Dannie226/TrackNote/server/internal/queries"
	"github.com/Dannie226/TrackNote/server/internal/storage"
	"github.com/jackc/pgx/v5"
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

func RequestDelete(c *email.EmailClient) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		logger := middleware.GetLogger(r.Context())
		userId := middleware.GetUserID(r.Context())
		globalSel := middleware.GetGlobalSelector(r.Context())

		token := [256]byte{}
		rand.Read(token[:])

		redirectURL := "https://tracknoteapp.com/account/delete/page?delete_token=" + base64.RawURLEncoding.EncodeToString(token[:])

		q, tx := middleware.GetQueries(r.Context())

		err := q.AddDeleteToken(r.Context(), token[:], userId, time.Now().Add(5*time.Minute))

		if err != nil {
			logger.Error("Failed to create delete token", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		emailInfo, err := q.GetUserEmail(r.Context(), userId)

		if err != nil {
			logger.Error("Failed to get user email", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		email, err := globalSel.DecryptData(emailInfo.Email, emailInfo.EmailHash)

		if err != nil {
			logger.Error("Failed to decrypt user email", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		err = c.SendEmail(fmt.Sprintf(`You are recieving this email because someone requested an account deletion.
If that was not you, please disregard the email.
If it was you, please click the following link to delete your account.
<a href="%s">%s</a>`, redirectURL, redirectURL), string(email))

		if err != nil {
			logger.Error("Failed to send delete email", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		err = tx.Commit(r.Context())

		if err != nil {
			logger.Error("Failed to commit delete token", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		pool := middleware.GetPool(r.Context())

		time.AfterFunc(10*time.Minute, func() {
			q := queries.New(pool)
			_, err := q.RemoveDeleteToken(context.Background(), token[:])

			if err != nil && !errors.Is(err, pgx.ErrNoRows) {
				logger.Error("Failed to remove delete token", "error", err)
			}
		})
	}
}

func GetDeletePage(w http.ResponseWriter, r *http.Request) {
	w.Write([]byte(`<!DOCTYPE html>
<html>
	<head>
		<title>TrackNote Account Deletion</title>
	</head>
	<body>
		<p id="result">Please wait while your account gets deleted</p>
	</body>
	<script>
		const res = document.getElementById("result")
		const params = new URLSearchParams(window.location.search);

		fetch("/account/delete/verify?delete_token=" + params.get("delete_token"), {
			method: "POST",
		}).then(r => {
			if (!r.ok) {
				res.innerText = "Account Deletion Failed";
			} else {
				res.innerText = "Account Deletion Succeeded";
			}
		})
	</script>
</html>`))
}

func DeleteAccount(storage *storage.S3FileStore) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		logger := middleware.GetLogger(r.Context())
		manager := middleware.GetKeyManager(r.Context())

		deleteToken := r.URL.Query().Get("delete_token")

		if deleteToken == "" {
			logger.Error("Failed to get delete token")
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		tok, err := base64.RawURLEncoding.DecodeString(deleteToken)

		if err != nil {
			logger.Error("Failed to decode delete token", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		q, tx := middleware.GetQueries(r.Context())

		userInfo, err := q.RemoveDeleteToken(r.Context(), tok)

		if err != nil {
			logger.Error("Failed to remove delete token", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		if userInfo.Expiry.Before(time.Now()) {
			logger.Error("Delete token has expired")
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		noteIds, err := q.DeleteUserNotes(r.Context(), userInfo.UserID)

		if err != nil {
			logger.Error("Failed to delete user notes", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		pluginIds, err := q.DeleteUserPlugins(r.Context(), userInfo.UserID)

		if err != nil {
			logger.Error("Failed to delete user plugins", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		err = manager.DeleteUserKeys(r.Context(), userInfo.UserID, q)

		if err != nil {
			logger.Error("Failed to delete user keys", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		err = q.DeleteUser(r.Context(), userInfo.UserID)

		if err != nil {
			logger.Error("Failed to delete user info", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		err = tx.Commit(r.Context())

		if err != nil {
			logger.Error("Failed to commit user deletion", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		w.WriteHeader(http.StatusOK)

		for _, id := range noteIds {
			storage.DirectDeleteNote(id)
		}

		for _, id := range pluginIds {
			storage.DirectDeletePlugin(id)
		}
	}
}
