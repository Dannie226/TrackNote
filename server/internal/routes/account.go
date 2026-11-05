package routes

import (
	"encoding/json/v2"
	"net/http"

	"github.com/Dannie226/TrackNote/server/internal/middleware"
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
