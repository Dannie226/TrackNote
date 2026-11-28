package collab

import (
	"bufio"
	"bytes"
	"context"
	"encoding/json/jsontext"
	"encoding/json/v2"
	"errors"
	"fmt"
	"io"
	"net/http"
	"sync"

	"github.com/Dannie226/TrackNote/server/internal/middleware"
	"github.com/Dannie226/TrackNote/server/internal/queries"
	"github.com/Dannie226/TrackNote/server/internal/routes"
	"github.com/Dannie226/TrackNote/server/internal/storage"
)

type pauseInfo struct {
	FileName string `json:"file_name"`
}

func PauseNoteUpdates(h *CollabHub) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		logger := middleware.GetLogger(r.Context())
		userId := middleware.GetUserID(r.Context())
		userSel := middleware.GetUserSelector(r.Context())

		data, err := io.ReadAll(r.Body)

		if err != nil {
			logger.Error("Failed to read request body", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		info := pauseInfo{}

		err = json.Unmarshal(data, &info)

		if err != nil {
			logger.Error("Failed to unmarshal pause request", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		q, _ := middleware.GetQueries(r.Context())

		nameHash := userSel.GetDataHash([]byte(info.FileName))

		noteId, err := q.GetNoteID(r.Context(), userId, nameHash)

		if err != nil {
			logger.Error("Failed to get note id", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		err = h.PauseUpdates(noteId)

		if err != nil {
			logger.Error("Failed to pause note updates", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		count, err := h.GetUpdateCount(noteId)

		if err != nil {
			logger.Error("Failed to get total number of updates", "error", err)
			w.WriteHeader(http.StatusInternalServerError)

			// Because PauseUpdates succeeded, the note is locked,
			// and exists, meaning no one else can get in the way
			// and unlock the note, and no error will occur
			// I am ignoring a race condition with
			// ResumeNoteUpdates assuming that the user waits for
			// this request to succeed or fail before continuing
			h.ResumeUpdates(noteId)

			return
		}

		// Send number of updates to client so that way
		// they can wait until they get all updates to
		// save the note
		w.WriteHeader(http.StatusOK)
		fmt.Fprintf(w, "%d", count)
	}
}

func UploadNoteFile(storage *storage.FileStore, h *CollabHub) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		logger := middleware.GetLogger(r.Context())
		userId := middleware.GetUserID(r.Context())
		userSel := middleware.GetUserSelector(r.Context())

		q, tx := middleware.GetQueries(r.Context())

		err := routes.ValidateUploadToken(r, userId, q)

		if err != nil {
			logger.Error("Failed to validate upload token", "error", err)
			w.WriteHeader(http.StatusUnauthorized)
			return
		}

		fileName := r.Header.Get("x-track-note-file-name")

		if fileName == "" {
			logger.Error("No file name given")
			w.WriteHeader(http.StatusUnauthorized)
			return
		}

		fileHash := userSel.GetDataHash([]byte(fileName))

		noteId, err := q.GetNoteID(r.Context(), userId, fileHash)

		if err != nil {
			logger.Error("Failed to get note id", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		collab, err := q.GetNoteCollab(r.Context(), noteId)

		if err != nil {
			logger.Error("Failed to get if note is collaborating", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		if !collab {
			logger.Error("Note is not being collaborated on")
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		err = storage.StoreNote(r.Context(), r.Body, fileName, userId, userSel, q)

		if err != nil {
			logger.Error("Failed to store note", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		// Clearing updates because after uploading the note file, the updates
		// start over.
		err = h.ClearUpdates(noteId)

		if err != nil {
			logger.Error("Failed to clear note updates", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		err = tx.Commit(r.Context())

		if err != nil {
			logger.Error("Failed to commit file storage", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		w.WriteHeader(http.StatusOK)
	}
}

type resumeInfo struct {
	FileName string `json:"file_name"`
}

func ResumeNoteUpdates(h *CollabHub) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		logger := middleware.GetLogger(r.Context())
		userId := middleware.GetUserID(r.Context())
		userSel := middleware.GetUserSelector(r.Context())

		data, err := io.ReadAll(r.Body)

		if err != nil {
			logger.Error("Failed to read request body", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		info := resumeInfo{}

		err = json.Unmarshal(data, &info)

		if err != nil {
			logger.Error("Failed to unmarshal unpause request", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		q, _ := middleware.GetQueries(r.Context())

		nameHash := userSel.GetDataHash([]byte(info.FileName))

		noteId, err := q.GetNoteID(r.Context(), userId, nameHash)

		if err != nil {
			logger.Error("Failed to get note id", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		err = h.ResumeUpdates(noteId)

		if err != nil {
			logger.Error("Failed to unpause note updates", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		w.WriteHeader(http.StatusOK)
	}
}

type collabStartInfo struct {
	FileName string `json:"file_name"`
}

func StartCollaboration(h *CollabHub) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		logger := middleware.GetLogger(r.Context())
		userId := middleware.GetUserID(r.Context())
		userSel := middleware.GetUserSelector(r.Context())

		data, err := io.ReadAll(r.Body)

		if err != nil {
			logger.Error("Failed to read request body", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		info := collabStartInfo{}

		err = json.Unmarshal(data, &info)

		if err != nil {
			logger.Error("Failed to unmarshal collaboration start request", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		q, tx := middleware.GetQueries(r.Context())

		nameHash := userSel.GetDataHash([]byte(info.FileName))

		noteId, err := q.GetNoteID(r.Context(), userId, nameHash)

		if err != nil {
			logger.Error("Failed to get note id", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		err = q.SetNoteCollab(r.Context(), true, noteId)

		if err != nil {
			logger.Error("Failed to update note status", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		err = h.StartCollab(noteId)

		if err != nil {
			logger.Error("Failed to start collaboration", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		err = tx.Commit(r.Context())

		if err != nil {
			logger.Error("Failed to commit collab status update", "error", err)

			err = h.EndCollab(noteId)

			if err != nil {
				logger.Error("Failed to stop collab", "error", err)
			}

			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		w.WriteHeader(http.StatusOK)
	}
}

type collabEndInfo struct {
	FileName string `json:"file_name"`
}

func EndCollaboration(h *CollabHub) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		logger := middleware.GetLogger(r.Context())
		userId := middleware.GetUserID(r.Context())
		userSel := middleware.GetUserSelector(r.Context())

		data, err := io.ReadAll(r.Body)

		if err != nil {
			logger.Error("Failed to read request body", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		info := collabEndInfo{}

		err = json.Unmarshal(data, &info)

		if err != nil {
			logger.Error("Failed to unmarshal collaboration end request", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		q, tx := middleware.GetQueries(r.Context())

		nameHash := userSel.GetDataHash([]byte(info.FileName))

		noteId, err := q.GetNoteID(r.Context(), userId, nameHash)

		if err != nil {
			logger.Error("Failed to get note id", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		err = q.SetNoteCollab(r.Context(), false, noteId)

		if err != nil {
			logger.Error("Failed to update note status", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		err = h.EndCollab(noteId)

		if err != nil {
			logger.Error("Failed to end collaboration", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		err = tx.Commit(r.Context())

		// Just hope this branch never gets taken...
		// There isn't really a good way to handle this error
		// case because the EndCollab function also throws away
		// all the live updates that occurred, meaning I can't
		// just restart the collaboration, but also the database
		// still says that the note is being collaborated on...
		// IDK how to handle that error, but we can just hope it
		// doesn't come up...
		if err != nil {
			logger.Error("Failed to update collaboration status", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
		}

		w.WriteHeader(http.StatusOK)
	}
}

type collabJoinInfo struct {
	FileName string `json:"file_name"`
	Owner    string `json:"owner"`
}

func JoinCollaboration(h *CollabHub) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		logger := middleware.GetLogger(r.Context())
		userId := middleware.GetUserID(r.Context())
		userSel := middleware.GetUserSelector(r.Context())
		globalSel := middleware.GetGlobalSelector(r.Context())
		manager := middleware.GetKeyManager(r.Context())

		c := http.NewResponseController(w)

		err := c.EnableFullDuplex()

		if err != nil {
			logger.Error("Failed to enable full duplex communication", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		scanner := bufio.NewScanner(r.Body)

		ok := scanner.Scan()

		if !ok {
			logger.Error("Failed to read request body", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		info := collabJoinInfo{}

		err = json.Unmarshal(scanner.Bytes(), &info)

		if err != nil {
			logger.Error("Failed to unmarshal collaboration join request", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		q, _ := middleware.GetQueries(r.Context())

		emailHash := globalSel.GetDataHash([]byte(info.Owner))

		ownerId, err := q.GetUserIDByEmail(r.Context(), emailHash)

		if err != nil {
			logger.Error("Failed to get owner user id", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		ownerSel, err := manager.GetUserEncrypter(r.Context(), ownerId)

		if err != nil {
			logger.Error("Failed to get owner selector", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		nameHash := ownerSel.GetDataHash([]byte(info.FileName))

		noteId, err := q.GetNoteID(r.Context(), ownerId, nameHash)

		if err != nil {
			logger.Error("Failed to get note id", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		canEdit := true

		if ownerId != userId {
			perms, err := q.GetSharePermission(r.Context(), userId, noteId)

			if err != nil {
				logger.Error("Failed to get note share permissions", "error", err)
				w.WriteHeader(http.StatusInternalServerError)
				return
			}

			canEdit = perms == queries.PermissionLevelEditor
		}

		updates, err := h.JoinCollab(noteId, userId)

		if err != nil {
			logger.Error("Failed to join collaboration", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		initUpdates, err := h.GetUpdates(noteId)

		if err != nil {
			logger.Error("Failed to get starting updates", "error", err)
			w.WriteHeader(http.StatusInternalServerError)
			return
		}

		collabCtx, cancel := context.WithCancelCause(r.Context())
		wg := sync.WaitGroup{}

		type clientUpdate struct {
			UpdateId uint64 `json:"update_id"`
			Update   string `json:"update"`
		}

		// Only let editors send updates
		if canEdit {
			clientUpdates := make(chan clientUpdate, 4)

			wg.Go(func() {
				defer close(clientUpdates)
				for {

					ok := scanner.Scan()

					if !ok {
						cancel(scanner.Err())
						return
					}

					update := clientUpdate{}

					err := json.Unmarshal(scanner.Bytes(), &update)

					if err != nil {
						cancel(err)
						return
					}

					clientUpdates <- update
				}
			})

			wg.Go(func() {
				for {
					select {
					case update, ok := <-clientUpdates:
						if !ok {
							// No cancel here because the read goroutine
							// is handling that
							// No body close is required either because
							// the context gets closed, the read goroutine
							// exits meaning that r.Body will be closed
							// by the handler
							return
						}

						err := h.BroadcastUpdate(noteId, userId, update.Update, update.UpdateId)

						if err != nil {
							cancel(err)
							r.Body.Close()
							return
						}
					case <-collabCtx.Done():
						return
					}
				}
			})
		} else {
			// Just black hole all input from client who can't edit...
			wg.Go(func() {
				io.Copy(io.Discard, r.Body)
			})
		}

		wg.Go(func() {
			buf := bytes.NewBuffer(nil)
			f, ok := w.(http.Flusher)

			if !ok {
				cancel(errors.New("HTTP writer doesn't implement flusher"))
				r.Body.Close()
				return
			}

			var lastId uint64
			hasFirst := false

			for id, u := range initUpdates {
				lastId = uint64(id)
				hasFirst = true

				i := UpdateInfo{
					Type:     Update,
					SerialID: lastId,
					UpdateID: lastId,
					Update:   u,
				}

				// 90% sure this can never error, but checking anyway
				err := json.MarshalWrite(buf, i, jsontext.Multiline(false))

				if err != nil {
					cancel(err)
					r.Body.Close()
					return
				}

				buf.WriteByte('\n')

				_, err = buf.WriteTo(w)

				if err != nil {
					cancel(err)
					r.Body.Close()
					return
				}

				buf.Reset()
			}

			f.Flush()

			for {
				select {
				case update, ok := <-updates:
					if !ok {
						cancel(nil)
						r.Body.Close()
						return
					}

					// Don't send duplicate updates because
					// updates could have been sent during
					// initialization that also got sent
					// through the channel
					if hasFirst && update.SerialID <= uint64(lastId) {
						continue
					}

					// Updating the flag in case other updates come through,
					// particularly a reset update
					// After the first update set, setting this to false means
					// all further updates come through.
					hasFirst = false

					// 90% sure this can never error, but checking anyway
					err := json.MarshalWrite(buf, update, jsontext.Multiline(false))

					if err != nil {
						cancel(err)
						r.Body.Close()
						return
					}

					// Docs say err is always nil
					buf.WriteByte('\n')

					_, err = buf.WriteTo(w)

					if err != nil {
						cancel(err)
						r.Body.Close()
						return
					}

					f.Flush()

					buf.Reset()

				case <-collabCtx.Done():
					return
				}
			}
		})

		wg.Wait()

		err = h.ExitCollab(noteId, userId)

		// Shouldn't ever be hit, but checking anyway
		if err != nil && !errors.Is(err, ErrNoCollab) {
			logger.Error("Failed to exit collaboration", "error", err)
		}

		err = collabCtx.Err()

		if err != nil && !errors.Is(err, context.Canceled) {
			logger.Error("Collaboration context had an error", "error", err)
		}

		err = context.Cause(collabCtx)

		if err != nil {
			logger.Error("Collaboration updates failed", "error", err)
		}
	}
}
