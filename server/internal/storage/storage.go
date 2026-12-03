package storage

import (
	"compress/gzip"
	"context"
	"crypto/rand"
	"crypto/sha256"
	"encoding/base64"
	"errors"
	"fmt"
	"io"
	"time"

	"github.com/Dannie226/TrackNote/server/internal/keys"
	"github.com/Dannie226/TrackNote/server/internal/queries"
	"github.com/jackc/pgx/v5"
	"github.com/jackc/pgx/v5/pgtype"
	"golang.org/x/sync/errgroup"
)

type idQueue struct {
	items []string
	head  int
	tail  int

	hasElements bool
}

func (q *idQueue) insert(id string) {
	if q.head == q.tail && q.hasElements {

		newBuf := make([]string, len(q.items)*2)

		l := copy(newBuf, q.items[q.head:])
		copy(newBuf[l:], q.items[:q.head])

		q.head = 0
		q.tail = len(q.items)
		q.items = newBuf
	}

	q.items[q.tail] = id

	q.tail++
	q.hasElements = true

	if q.tail == len(q.items) {
		q.tail = 0
	}
}

func (q *idQueue) remove() string {
	if q.head == q.tail && !q.hasElements {
		return ""
	}

	id := q.items[q.head]
	q.head++

	if q.head == len(q.items) {
		q.head = 0
	}

	if q.head == q.tail {
		q.hasElements = false
	}

	return id
}

func (q *idQueue) len() int {
	if q.head > q.tail {
		return q.tail + len(q.items) - q.head
	} else if q.head == q.tail {
		if q.hasElements {
			return len(q.items)
		} else {
			return 0
		}
	} else {
		return q.tail - q.head
	}
}

type FileStore struct {
	backend    StorageBackend
	deleteChan chan string
}

func deleteItems(c chan string, backend StorageBackend) {
	q := idQueue{
		items: make([]string, 8),
	}
	for {
		if q.len() == 0 {
			q.insert(<-c)
		}

	outer:
		for {
			select {
			case id := <-c:
				q.insert(id)

			default:
				break outer
			}
		}

		id := q.remove()
		err := backend.DeleteFile(context.Background(), id)

		if err != nil {
			q.insert(id)
		}
	}
}

func NewFileStore(backend StorageBackend) *FileStore {
	c := make(chan string, 16)

	go deleteItems(c, backend)

	return &FileStore{
		backend:    backend,
		deleteChan: c,
	}
}

func (s *FileStore) getNoteObjectId(objectId []byte) string {
	return "note_obj_" + base64.RawURLEncoding.EncodeToString(objectId)
}

func (s *FileStore) getPluginObjectId(objectId []byte) string {
	return "plugin_obj_" + base64.RawURLEncoding.EncodeToString(objectId)
}

func (s *FileStore) writeToBucket(
	ctx context.Context,
	key [32]byte, iv [12]byte,
	objectID string, file io.Reader,
) error {
	rd, wr := io.Pipe()

	enc, err := NewEncrypter(wr, key, iv)

	if err != nil {
		return fmt.Errorf("Failed to create data encrypter: %w", err)
	}

	// Error can be ignored because best compression is a
	// valid level
	w, _ := gzip.NewWriterLevel(enc, gzip.BestCompression)

	eg, ectx := errgroup.WithContext(ctx)

	eg.Go(func() (e error) {
		defer (func() {
			wr.CloseWithError(e)
		})()

		_, err := io.Copy(w, file)

		if err != nil {
			return err
		}

		err = w.Close()

		if err != nil {
			return err
		}

		err = enc.Close()

		if err != nil {
			return err
		}

		return nil
	})

	eg.Go(func() error {
		return s.backend.WriteFile(ectx, rd, objectID)
	})

	return eg.Wait()
}

func (s *FileStore) StoreNote(
	ctx context.Context,
	file io.Reader, fileName string,
	userId int64, userEnc *keys.SelectingEncrypter,
	q *queries.Queries,
) error {
	var noteKey [32]byte
	var iv [12]byte
	var objectId []byte

	encName, nameHash := userEnc.EncryptData([]byte(fileName))

	noteInfo, err := q.GetNoteInfo(ctx, userId, nameHash)

	if err != nil && !errors.Is(err, pgx.ErrNoRows) {
		return fmt.Errorf("Failed to check if note has info: %w", err)
	}

	if err != nil {
		rand.Read(noteKey[:])
		rand.Read(iv[:])
		objectId = make([]byte, 8)

		rand.Read(objectId)

		encKey := userEnc.EncryptRawData(noteKey[:])

		err = q.CreateNoteInfo(ctx, queries.CreateNoteInfoParams{
			Key:      encKey,
			Iv:       iv[:],
			Owner:    userId,
			Name:     encName,
			NameHash: nameHash,
			ObjectID: objectId[:],
		})

		if err != nil {
			return fmt.Errorf("Failed to create note identification: %w", err)
		}
	} else {
		err := q.SetNoteUpdate(ctx, noteInfo.ID)

		if err != nil {
			return fmt.Errorf("Failed to set note update time: %w", err)
		}

		decKey, err := userEnc.DecryptData(noteInfo.Key, nil)

		if err != nil {
			return fmt.Errorf("Failed to decrypt note key: %w", err)
		}

		if len(decKey) != 32 {
			return fmt.Errorf("Decrypted key length is not 32")
		}

		if len(noteInfo.Iv) != 12 {
			return fmt.Errorf("Note IV length is not 12")
		}

		copy(noteKey[:], decKey)
		copy(iv[:], noteInfo.Iv)

		objectId = noteInfo.ObjectID
	}

	objectIdStr := s.getNoteObjectId(objectId)

	err = s.writeToBucket(ctx, noteKey, iv, objectIdStr, file)

	return err
}

func (s *FileStore) StorePlugin(
	ctx context.Context,
	file io.Reader, pluginName, description string,
	userId int64, userEnc *keys.SelectingEncrypter,
	q *queries.Queries,
) error {
	var noteKey [32]byte
	var iv [12]byte
	var objectId []byte

	pluginInfo, err := q.GetPluginInfo(ctx, userId, pluginName)

	if err != nil && !errors.Is(err, pgx.ErrNoRows) {
		return fmt.Errorf("Failed to check if note has info: %w", err)
	}

	if err != nil {
		rand.Read(noteKey[:])
		rand.Read(iv[:])
		objectId = make([]byte, 256)

		rand.Read(objectId)

		encKey := userEnc.EncryptRawData(noteKey[:])

		id, err := q.CreatePluginInfo(ctx, queries.CreatePluginInfoParams{
			Key:         encKey,
			Iv:          iv[:],
			Owner:       userId,
			Name:        pluginName,
			Description: description,
			Checksum:    make([]byte, 0),
			ObjectID:    objectId[:],
		})

		if err != nil {
			return fmt.Errorf("Failed to create plugin identification: %w", err)
		}

		pluginInfo.ID = id
	} else {
		decKey, err := userEnc.DecryptData(pluginInfo.Key, nil)

		if err != nil {
			return fmt.Errorf("Failed to decrypt plugin key: %w", err)
		}

		if len(decKey) != 32 {
			return fmt.Errorf("Decrypted key length is not 32")
		}

		if len(pluginInfo.Iv) != 12 {
			return fmt.Errorf("Note IV length is not 12")
		}

		err = q.UpdatePluginDescription(ctx, description, pluginInfo.ID)

		if err != nil {
			return fmt.Errorf("Failed to update plugin description: %w", err)
		}

		copy(noteKey[:], decKey)
		copy(iv[:], pluginInfo.Iv)

		objectId = pluginInfo.ObjectID
	}

	objectIdStr := s.getPluginObjectId(objectId)

	h := sha256.New()
	r := io.TeeReader(file, h)

	err = s.writeToBucket(ctx, noteKey, iv, objectIdStr, r)

	if err != nil {
		return err
	}

	hash := h.Sum(nil)

	err = q.UpdatePluginChecksum(ctx, hash, pluginInfo.ID)

	if err != nil {
		s.deleteChan <- objectIdStr

		return err
	}

	return nil
}

func (s *FileStore) readFromBucket(
	ctx context.Context,
	key [32]byte, iv [12]byte,
	objectID string, output io.Writer,
) error {
	rd, wr := io.Pipe()

	eg, ectx := errgroup.WithContext(ctx)

	eg.Go(func() error {
		err := s.backend.ReadFile(ectx, wr, objectID)
		wr.CloseWithError(err)

		return err
	})

	dec, err := NewDecrypter(rd, key, iv)

	if err != nil {
		return fmt.Errorf("Failed to create object decrypter: %w", err)
	}

	r, err := gzip.NewReader(dec)

	if err != nil {
		return fmt.Errorf("Failed to create new GZIP reader: %w", err)
	}

	eg.Go(func() (e error) {
		_, err = io.Copy(output, r)

		return err
	})

	return eg.Wait()
}

func (s *FileStore) GetNote(
	ctx context.Context,
	output io.Writer, fileName string,
	userId int64, userEnc *keys.SelectingEncrypter,
	q *queries.Queries,
) error {
	nameHash := userEnc.GetDataHash([]byte(fileName))

	info, err := q.GetNoteInfo(ctx, userId, nameHash)

	if err != nil {
		return fmt.Errorf("Failed to get note information: %w", err)
	}

	objectIdStr := s.getNoteObjectId(info.ObjectID)

	decKey, err := userEnc.DecryptData(info.Key, nil)

	if err != nil {
		return fmt.Errorf("Failed to decrypt note key: %w", err)
	}

	if len(decKey) != 32 {
		return fmt.Errorf("Key is of incorrect length: %w", err)
	}

	if len(info.Iv) != 12 {
		return fmt.Errorf("IV is of incorrect length: %w", err)
	}

	noteKey := [32]byte{}
	iv := [12]byte{}

	copy(noteKey[:], decKey)
	copy(iv[:], info.Iv)

	return s.readFromBucket(ctx, noteKey, iv, objectIdStr, output)
}

func (s *FileStore) GetPlugin(
	ctx context.Context,
	output io.Writer, pluginName string,
	userId int64, userEnc *keys.SelectingEncrypter,
	q *queries.Queries,
) error {
	info, err := q.GetPluginInfo(ctx, userId, pluginName)

	if err != nil {
		return fmt.Errorf("Failed to get plugin information: %w", err)
	}

	objectIdStr := s.getPluginObjectId(info.ObjectID)
	decKey, err := userEnc.DecryptData(info.Key, nil)

	if err != nil {
		return fmt.Errorf("Failed to decrypt plugin key: %w", err)
	}

	if len(decKey) != 32 {
		return fmt.Errorf("Key is of incorrect length: %w", err)
	}

	if len(info.Iv) != 12 {
		return fmt.Errorf("IV is of incorrect length: %w", err)
	}

	pluginKey := [32]byte{}
	iv := [12]byte{}

	copy(pluginKey[:], decKey)
	copy(iv[:], info.Iv)

	return s.readFromBucket(ctx, pluginKey, iv, objectIdStr, output)
}

func (s *FileStore) copyObject(
	ctx context.Context,
	srcObject string, dstObject string,
	srcKey [32]byte, srcIV [12]byte,
	dstKey [32]byte, dstIV [12]byte,
) error {
	rdRd, rdWr := io.Pipe()
	wrRd, wrWr := io.Pipe()

	eg, ectx := errgroup.WithContext(ctx)

	eg.Go(func() error {
		err := s.backend.ReadFile(ectx, wrWr, srcObject)
		wrWr.CloseWithError(err)

		return err
	})

	eg.Go(func() error {
		return s.backend.WriteFile(ectx, rdRd, dstObject)
	})

	enc, err := NewEncrypter(rdWr, dstKey, dstIV)

	if err != nil {
		return fmt.Errorf("Failed to create destination encrypter: %w", err)
	}

	// Error can be ignored because best compression is a
	// valid level
	w, _ := gzip.NewWriterLevel(enc, gzip.BestCompression)

	dec, err := NewDecrypter(wrRd, srcKey, srcIV)

	if err != nil {
		return fmt.Errorf("Failed to create source decrypter: %w", err)
	}

	r, err := gzip.NewReader(dec)

	if err != nil {
		return fmt.Errorf("Failed to create new GZIP reader: %w", err)
	}

	eg.Go(func() (e error) {
		_, err = io.Copy(w, r)

		if err != nil {
			rdWr.CloseWithError(err)
			return err
		}

		err = w.Close()

		if err != nil {
			rdWr.CloseWithError(err)
			return err
		}

		err = enc.Close()

		rdWr.CloseWithError(err)
		return err
	})

	return eg.Wait()
}

func (s *FileStore) CopyNote(
	ctx context.Context,
	ogName, copyName string,
	ownerId int64, ownerEnc *keys.SelectingEncrypter,
	recvId int64, recvEnc *keys.SelectingEncrypter,
	q *queries.Queries,
) error {
	nameHash := ownerEnc.GetDataHash([]byte(ogName))

	info, err := q.GetNoteInfo(ctx, ownerId, nameHash)

	if err != nil {
		return fmt.Errorf("Failed to get note information: %w", err)
	}

	decKey, err := ownerEnc.DecryptData(info.Key, nil)

	if err != nil {
		return fmt.Errorf("Failed to get note decryption key: %w", err)
	}

	if len(decKey) != 32 {
		return fmt.Errorf("Decryption key is of incorrect length")
	}

	if len(info.Iv) != 12 {
		return fmt.Errorf("Decryption IV is of incorrect length")
	}

	var srcKey [32]byte
	var srcIv [12]byte

	copy(srcKey[:], decKey)
	copy(srcIv[:], info.Iv)

	var dstKey [32]byte
	var dstIv [12]byte
	var objectId [8]byte

	rand.Read(dstKey[:])
	rand.Read(dstIv[:])
	rand.Read(objectId[:])

	newEncName, newNameHash := recvEnc.EncryptData([]byte(copyName))
	encKey := recvEnc.EncryptRawData(dstKey[:])

	dstId := s.getNoteObjectId(objectId[:])
	srcId := s.getNoteObjectId(info.ObjectID)

	err = q.CreateNoteInfo(ctx, queries.CreateNoteInfoParams{
		Key:      encKey,
		Iv:       dstIv[:],
		Owner:    recvId,
		Name:     newEncName,
		NameHash: newNameHash,
		ObjectID: objectId[:],
		CopiedFrom: pgtype.Int8{
			Int64: info.ID,
			Valid: true,
		},
		CopyDate: pgtype.Timestamptz{
			Time:             time.Now(),
			Valid:            true,
			InfinityModifier: pgtype.Finite,
		},
	})

	if err != nil {
		return fmt.Errorf("Failed to create new note: %w", err)
	}

	return s.copyObject(
		ctx,
		srcId, dstId,
		srcKey, srcIv,
		dstKey, dstIv,
	)
}

func (s *FileStore) DeleteNote(
	ctx context.Context,
	fileName string,
	userId int64, userEnc *keys.SelectingEncrypter,
	q *queries.Queries,
) error {
	nameHash := userEnc.GetDataHash([]byte(fileName))

	info, err := q.GetNoteInfo(ctx, userId, nameHash)

	if err != nil {
		return fmt.Errorf("Failed to get note information: %w", err)
	}

	objectIdStr := s.getNoteObjectId(info.ObjectID)

	rows, err := q.DeleteNote(ctx, info.ID)

	if err != nil {
		return fmt.Errorf("Failed to delete note: %w", err)
	}

	if rows != 1 {
		return fmt.Errorf("Failed to delete note: no rows found")
	}

	s.deleteChan <- objectIdStr

	return nil
}

func (s *FileStore) DeletePlugin(
	ctx context.Context,
	pluginName string,
	userId int64, userEnc *keys.SelectingEncrypter,
	q *queries.Queries,
) error {
	info, err := q.GetPluginInfo(ctx, userId, pluginName)

	if err != nil {
		return fmt.Errorf("Failed to get plugin information: %w", err)
	}

	objectIdStr := s.getPluginObjectId(info.ObjectID)

	rows, err := q.DeletePlugin(ctx, info.ID)

	if err != nil {
		return fmt.Errorf("Failed to delete plugin: %w", err)
	}

	if rows != 1 {
		return fmt.Errorf("Failed to delete plugin: no rows found")
	}

	s.deleteChan <- objectIdStr

	return nil
}

func (s *FileStore) DirectDeleteNote(objectId []byte) {
	key := s.getNoteObjectId(objectId)
	s.deleteChan <- key
}

func (s *FileStore) DirectDeletePlugin(objectId []byte) {
	key := s.getPluginObjectId(objectId)
	s.deleteChan <- key
}
