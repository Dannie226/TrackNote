package collab

import (
	"errors"
	"iter"
	"sync"
)

type noteGroup struct {
	users   map[int64]chan<- any
	updates *ConcurrentList[any]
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

func (h *CollabHub) StartCollab(noteId int64) error {
	h.m.Lock()
	defer h.m.Unlock()

	if _, ok := h.groups[noteId]; ok {
		return ErrCollabExists
	}

	h.groups[noteId] = &noteGroup{
		users:   make(map[int64]chan<- any),
		updates: NewConcurrentList[any](),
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

func (h *CollabHub) JoinCollab(noteId, userId int64) (<-chan any, error) {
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

	c := make(chan any, 8)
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

func (h *CollabHub) BroadcastUpdate(noteId, userId int64, update any) error {
	h.m.RLock()
	defer h.m.RUnlock()

	g, ok := h.groups[noteId]

	if !ok {
		return ErrNoCollab
	}

	g.m.RLock()
	defer g.m.RUnlock()

	g.updates.Insert(update)

	for id, c := range g.users {
		if id == userId {
			continue
		}

		c <- update
	}

	return nil
}

func (h *CollabHub) GetUpdates(noteId int64) (iter.Seq2[int, any], error) {
	h.m.RLock()
	defer h.m.RUnlock()

	g, ok := h.groups[noteId]

	if !ok {
		return nil, ErrNoCollab
	}

	return g.updates.All(), nil
}
