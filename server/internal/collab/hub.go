package collab

import (
	"encoding/json/v2"
	"errors"
	"fmt"
	"iter"
	"sync"
)

type updateType int

const (
	Update      updateType = 0
	Reserialize updateType = 1
	Reset       updateType = 2
	Acknowledge updateType = 3
)

func (a *updateType) UnmarshalJSON(b []byte) error {
	var s string

	if err := json.Unmarshal(b, &s); err != nil {
		return err
	}

	switch s {
	case "update":
		*a = Update

	case "reserialize":
		*a = Reserialize

	case "reset":
		*a = Reset

	default:
		return fmt.Errorf("Unknown update type: %s", s)
	}

	return nil
}

func (a updateType) MarshalJSON() ([]byte, error) {
	var s string

	switch a {
	case Update:
		s = "update"

	case Reserialize:
		s = "reserialize"

	case Reset:
		s = "reset"

	case Acknowledge:
		s = "acknowledge"

	default:
		return nil, fmt.Errorf("Unknown update type: %v", s)
	}

	return json.Marshal(s)
}

type UpdateInfo struct {
	Type updateType `json:"type"`

	SerialID uint64 `json:"serial_id"`
	UpdateID uint64 `json:"update_id"`
	Update   string `json:"update_data"`
}

type noteGroup struct {
	users   map[int64]chan<- UpdateInfo
	updates *ConcurrentList[string]
	m       sync.RWMutex
}

type CollabHub struct {
	groups map[int64]*noteGroup
	m      sync.RWMutex
}

func NewCollabHub() *CollabHub {
	return &CollabHub{
		groups: make(map[int64]*noteGroup),
		m:      sync.RWMutex{},
	}
}

var ErrCollabExists error = errors.New("Collaboration already exists")
var ErrNoCollab error = errors.New("Collaboration doesn't exist")

var ErrUserJoined error = errors.New("User is already in collaboration")
var ErrNoUser error = errors.New("No user is in the collaboration")

var ErrNotPaused error = errors.New("Updates are not paused")

func (h *CollabHub) StartCollab(noteId int64) error {
	h.m.Lock()
	defer h.m.Unlock()

	if _, ok := h.groups[noteId]; ok {
		return ErrCollabExists
	}

	h.groups[noteId] = &noteGroup{
		users:   make(map[int64]chan<- UpdateInfo),
		updates: NewConcurrentList[string](),
	}

	return nil
}

func (h *CollabHub) EndCollab(noteId int64) error {
	h.m.Lock()
	defer h.m.Unlock()

	g, ok := h.groups[noteId]

	if !ok {
		return ErrNoCollab
	}

	for _, c := range g.users {
		close(c)
	}

	delete(h.groups, noteId)

	return nil
}

func (h *CollabHub) JoinCollab(noteId, userId int64) (<-chan UpdateInfo, error) {
	h.m.RLock()
	defer h.m.RUnlock()

	g, ok := h.groups[noteId]

	if !ok {
		return nil, ErrNoCollab
	}

	g.m.Lock()
	defer g.m.Unlock()

	if _, ok := g.users[userId]; ok {
		return nil, ErrUserJoined
	}

	c := make(chan UpdateInfo, 8)
	g.users[userId] = c

	return c, nil
}

func (h *CollabHub) ExitCollab(noteId, userId int64) error {
	h.m.RLock()
	defer h.m.RUnlock()

	g, ok := h.groups[noteId]

	if !ok {
		return ErrNoCollab
	}

	g.m.Lock()
	defer g.m.Unlock()

	c, ok := g.users[userId]
	if !ok {
		return ErrNoUser
	}

	close(c)

	delete(g.users, userId)

	return nil
}

func (h *CollabHub) BroadcastUpdate(noteId, userId int64, update string, updateID uint64) error {
	h.m.RLock()
	defer h.m.RUnlock()

	g, ok := h.groups[noteId]

	if !ok {
		return ErrNoCollab
	}

	g.m.RLock()
	defer g.m.RUnlock()

	serialID := uint64(g.updates.Insert(update))

	for id, c := range g.users {
		if id == userId {
			if updateID != serialID {
				c <- UpdateInfo{
					Type:     Reserialize,
					SerialID: serialID,
					UpdateID: updateID,
				}
			} else {
				c <- UpdateInfo{
					Type:     Acknowledge,
					SerialID: serialID,
					UpdateID: updateID,
				}
			}

			continue
		}

		c <- UpdateInfo{
			Type:     Update,
			SerialID: serialID,
			UpdateID: serialID,
			Update:   update,
		}
	}

	return nil
}

func (h *CollabHub) GetUpdates(noteId int64) (iter.Seq2[int, string], error) {
	h.m.RLock()
	defer h.m.RUnlock()

	g, ok := h.groups[noteId]

	if !ok {
		return nil, ErrNoCollab
	}

	return g.updates.All(), nil
}

func (h *CollabHub) GetUpdateCount(noteId int64) (int, error) {
	h.m.RLock()
	defer h.m.RUnlock()

	g, ok := h.groups[noteId]

	if !ok {
		return 0, ErrNoCollab
	}

	g.m.RLock()
	defer g.m.RUnlock()
	return g.updates.Len(), nil
}

func (h *CollabHub) PauseUpdates(noteId int64) error {
	h.m.RLock()
	defer h.m.RUnlock()

	g, ok := h.groups[noteId]

	if !ok {
		return ErrNoCollab
	}

	g.m.Lock()

	return nil
}

func (h *CollabHub) ClearUpdates(noteId int64) error {
	h.m.RLock()
	defer h.m.RUnlock()

	g, ok := h.groups[noteId]

	if !ok {
		return ErrNoCollab
	}

	if g.m.TryLock() {
		g.m.Unlock()
		return ErrNotPaused
	}

	l := g.updates.Len()
	g.updates.Clear()

	// If there are updates that got cleared...
	if l != 0 {
		// Tell all clients that updates are being
		// reset, and what the last id that was saved
		// was. Just allowing them to resend updates
		// that may have happened since then.
		// Hopefully won't be necessary to do because
		// in theory their updates should just be queueing
		// waiting for the upload to finish, but just in case.

		for _, c := range g.users {
			c <- UpdateInfo{
				Type:     Reset,
				SerialID: uint64(l - 1),
			}
		}
	}

	return nil
}

func (h *CollabHub) ResumeUpdates(noteId int64) error {
	h.m.RLock()
	defer h.m.RUnlock()

	g, ok := h.groups[noteId]

	if !ok {
		return ErrNoCollab
	}

	// More of a sanity check than anything else...
	// Technically it's not really preventing any race
	// conditions, but there isn't a lot I can do about
	// it. I need to be able to have singular access to
	// clearing the list and saving a note...
	if g.m.TryLock() {
		g.m.Unlock()
		return ErrNotPaused
	}

	g.m.Unlock()

	return nil
}
