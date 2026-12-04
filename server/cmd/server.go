package main

import (
	"context"
	"fmt"
	"net/http"

	"github.com/Dannie226/TrackNote/server/internal/auth"
	"github.com/Dannie226/TrackNote/server/internal/collab"
	"github.com/Dannie226/TrackNote/server/internal/keys"
	"github.com/Dannie226/TrackNote/server/internal/middleware"
	"github.com/Dannie226/TrackNote/server/internal/routes"
	"github.com/Dannie226/TrackNote/server/internal/storage"
	"github.com/aws/aws-sdk-go-v2/aws"
	"github.com/aws/aws-sdk-go-v2/service/ses"
	"github.com/jackc/pgx/v5/pgxpool"
)

func getServeMux(pool *pgxpool.Pool, cfg *Config, awsCfg aws.Config, m *keys.KeyManager) (http.Handler, error) {
	mux := http.NewServeMux()

	userSelector, err := m.GetSelectingEncrypter(context.Background(), "user_selector")

	if err != nil {
		return nil, fmt.Errorf("Failed to get user selector: %w", err)
	}

	client := ses.NewFromConfig(awsCfg)

	basicAuthenticator := auth.NewBasicAuthenticator(userSelector, m, client)
	googleOIDC, err := auth.NewOIDCAuthenticator(
		pool, m, userSelector,
		"https://accounts.google.com",
		cfg.ClientID, cfg.ClientSecret,
		"https://tracknoteapp.com",
		"/account/oidc/",
		"google",
	)

	if err != nil {
		return nil, fmt.Errorf("Failed to create google OIDC authenticator: %w", err)
	}

	strg := storage.NewFileStore(storage.NewS3Backend(awsCfg, "tracknote-bucket"))

	hub := collab.NewCollabHub()

	mux.Handle("/account/basic/", http.StripPrefix("/account/basic", basicAuthenticator.GetHandler()))

	mux.Handle("/account/oidc/google/", googleOIDC.GetHandler())

	mux.HandleFunc("GET /account/get_info", routes.GetAccountInfo)
	mux.HandleFunc("POST /account/change_password", routes.ChangePassword)

	mux.HandleFunc("POST /account/delete", routes.RequestDelete(client))
	mux.HandleFunc("GET /account/delete/page", routes.GetDeletePage)
	mux.HandleFunc("POST /account/delete/verify", routes.DeleteAccount(strg))
	mux.HandleFunc("POST /account/request_email_update", routes.RequestEmailUpdate(client))
	mux.HandleFunc("POST /account/update_email", routes.UpdateEmail)
	mux.HandleFunc("POST /account/update_username", routes.UpdateUsername)

	mux.HandleFunc("POST /upload/upload_token", routes.CreateUploadToken)

	mux.HandleFunc("POST /notes/share", routes.ShareNote)
	mux.HandleFunc("POST /notes/unshare", routes.UnshareNote)
	mux.HandleFunc("POST /notes/update_share", routes.UpdateNoteSharePermission)
	mux.HandleFunc("GET /notes/shared_with/{filename}", routes.GetNoteSharedWith)

	mux.HandleFunc("POST /notes/copy_owned", routes.CopyOwnedNote(strg))
	mux.HandleFunc("POST /notes/copy_shared", routes.CopySharedNote(strg))
	mux.HandleFunc("POST /notes/copy_public", routes.CopyPublicNote(strg))

	mux.HandleFunc("POST /notes/upload", routes.UploadNoteFile(strg))
	mux.HandleFunc("POST /notes/upload_shared", routes.UploadSharedNoteFile(strg))

	mux.HandleFunc("GET /notes/get_note/{filename}", routes.GetNoteFile(strg))
	mux.HandleFunc("GET /notes/get_shared/{owner}/{filename}", routes.GetSharedNoteFile(strg))

	mux.HandleFunc("POST /notes/rename", routes.RenameNoteFile)

	mux.HandleFunc("POST /notes/delete", routes.DeleteNoteFile(strg))

	mux.HandleFunc("GET /notes/list_accessible", routes.GetAccessibleNotes)

	mux.HandleFunc("POST /notes/publish", routes.PublishNote)
	mux.HandleFunc("POST /notes/unpublish", routes.UnpublishNote)

	mux.HandleFunc("GET /notes/public/{id}", routes.GetPublicNote(strg, m))
	mux.HandleFunc("GET /notes/public_id/{filename}", routes.GetPublicID)

	mux.HandleFunc("POST /notes/collab/pause", collab.PauseNoteUpdates(hub))
	mux.HandleFunc("POST /notes/collab/resume", collab.ResumeNoteUpdates(hub))
	mux.HandleFunc("POST /notes/collab/upload", collab.UploadNoteFile(strg, hub))
	mux.HandleFunc("POST /notes/collab/start", collab.StartCollaboration(hub))
	mux.HandleFunc("POST /notes/collab/end", collab.EndCollaboration(hub))
	mux.HandleFunc("POST /notes/collab/join", collab.JoinCollaboration(hub))

	mux.HandleFunc("POST /plugins/upload", routes.UploadPlugin(strg))
	mux.HandleFunc("POST /plugins/delete", routes.DeletePlugin(strg))
	mux.HandleFunc("GET /plugins/get/{owner}/{pluginname}", routes.GetPlugin(strg))
	mux.HandleFunc("GET /plugins/list/{searchstring}", routes.ListPlugins)
	mux.HandleFunc("GET /plugins/list_all", routes.ListPlugins)

	mux.Handle("GET /public/", http.StripPrefix("/public", routes.GetWebViewerHandler()))

	return middleware.StackMiddleware(
		mux,
		middleware.LoggingMiddleware,
		middleware.MaxBytesMiddleware(4*storage.KB, 8*storage.GB, map[string]bool{
			"/notes/upload":        true,
			"/notes/upload_shared": true,
			"/plugins/upload":      true,
			"/notes/collab/join":   true,
			"/notes/collab/upload": true,
		}),
		middleware.SqlMiddleware(pool),
		middleware.AuthMiddleware([]string{
			"/account/basic",
			"/account/oidc",
			"/account/delete/",
			"/public",
			"/notes/public/",
			"/home",
			"/privacy",
			"/tos",
		}, userSelector, m),
	), nil
}
