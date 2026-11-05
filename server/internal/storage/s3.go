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

	"github.com/Dannie226/TrackNote/server/internal/keys"
	"github.com/Dannie226/TrackNote/server/internal/queries"
	"github.com/aws/aws-sdk-go-v2/aws"
	"github.com/aws/aws-sdk-go-v2/service/s3"
	"github.com/jackc/pgx/v5"
	"golang.org/x/tools/go/types/objectpath"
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

type S3FileStore struct {
	client     *s3.Client
	bucket     *string
	deleteChan chan string
}

func deleteItems(c chan string, bucket *string, client *s3.Client) {
	q := idQueue{
		items: make([]string, 8),
	}
	for {
		if q.len() == 0 {
			q.insert(<-c)
		} else {
		outer:
			for {
				select {
				case id := <-c:
					q.insert(id)

				default:
					break outer
				}
			}
		}

		id := q.remove()
		_, err := client.DeleteObject(context.Background(), &s3.DeleteObjectInput{
			Bucket: bucket,
			Key:    &id,
		})

		if err != nil {
			q.insert(id)
		}
	}
}

func NewFileStore(cfg aws.Config, bucket string) *S3FileStore {
	client := s3.NewFromConfig(cfg)
	b := aws.String(bucket)

	c := make(chan string, 16)

	go deleteItems(c, b, client)

	return &S3FileStore{
		client:     client,
		bucket:     b,
		deleteChan: c,
	}
}

func (s *S3FileStore) writeToBucket(
	ctx context.Context,
	key [32]byte, iv [12]byte,
	objectID string, file io.Reader,
) error {
	pipeRead, pipeWrite := io.Pipe()

	enc, err := NewEncrypter(pipeWrite, key, iv)

	if err != nil {
		return fmt.Errorf("Failed to create data encrypter: %w", err)
	}

	// Error can be ignored because best compression is a
	// valid level
	w, _ := gzip.NewWriterLevel(enc, gzip.BestCompression)

	errCh := make(chan error)
	go (func() {
		defer close(errCh)

		_, err := io.Copy(w, file)

		if err != nil {
			err = fmt.Errorf("Failed to read file: %w", err)
			pipeWrite.CloseWithError(err)
			errCh <- err
			return
		}

		err = w.Close()
		if err != nil {
			err = fmt.Errorf("Failed to close gzip writer: %w", err)
			pipeWrite.CloseWithError(err)
			errCh <- err
			return
		}

		err = enc.Close()
		if err != nil {
			err = fmt.Errorf("Failed to read close encrypter: %w", err)
			pipeWrite.CloseWithError(err)
			errCh <- err
			return
		}

		pipeWrite.Close()
	})()

	_, err = s.client.PutObject(ctx, &s3.PutObjectInput{
		Bucket: s.bucket,
		Key:    &objectID,
		Body:   pipeRead,
	})

	pipeRead.Close()

	if ferr, ok := <-errCh; ok {
		return fmt.Errorf("Failed to read input file: %w", ferr)
	}

	if err != nil {
		return fmt.Errorf("Failed to create s3 object: %w", err)
	}

	return nil
}

func (s *S3FileStore) StoreNote(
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
		objectId = make([]byte, 256)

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

	objectIdStr := "note_obj_" + base64.RawURLEncoding.EncodeToString(objectId[:])

	err = s.writeToBucket(ctx, noteKey, iv, objectIdStr, file)

	return err
}

func (s *S3FileStore) StorePlugin(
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

	objectIdStr := "plugin_obj_" + base64.RawURLEncoding.EncodeToString(objectId[:])

	h := sha256.New()
	r := io.TeeReader(file, h)

	err = s.writeToBucket(ctx, noteKey, iv, objectIdStr, r)

	if err != nil {
		return err
	}

	hash := h.Sum(nil)

	err = q.UpdatePluginChecksum(ctx, hash, pluginInfo.ID)

	if err != nil {
		_, derr := s.client.DeleteObject(ctx, &s3.DeleteObjectInput{
			Bucket: s.bucket,
			Key:    &objectIdStr,
		})

		if derr != nil {
			return errors.Join(err, fmt.Errorf("Failed to remove newly created plugin from S3: %w", derr))
		}

		return err
	}

	return nil
}

func (s *S3FileStore) readFromBucket(
	ctx context.Context,
	key [32]byte, iv [12]byte,
	objectID string, output io.Writer,
) (bool, error) {
	out, err := s.client.GetObject(ctx, &s3.GetObjectInput{
		Bucket: s.bucket,
		Key:    &objectID,
	})

	if err != nil {
		return false, fmt.Errorf("Failed to get object from S3: %w", err)
	}

	dec, err := NewDecrypter(out.Body, key, iv)

	if err != nil {
		return false, fmt.Errorf("Failed to create object decrypter: %w", err)
	}

	r, err := gzip.NewReader(dec)

	if err != nil {
		return false, fmt.Errorf("Failed to create new GZIP reader: %w", err)
	}

	_, err = io.Copy(output, r)
	cerr := out.Body.Close()

	if err != nil {
		err = fmt.Errorf("Failed to read data from S3: %w", err)
	}

	if cerr != nil {
		cerr = fmt.Errorf("Failed to close S3 response body: %w", err)
	}

	return true, errors.Join(err, cerr)
}

func (s *S3FileStore) GetNote(
	ctx context.Context,
	output io.Writer, fileName string,
	userId int64, userEnc *keys.SelectingEncrypter,
	q *queries.Queries,
) (bool, error) {
	nameHash := userEnc.GetDataHash([]byte(fileName))

	info, err := q.GetNoteInfo(ctx, userId, nameHash)

	if err != nil {
		return false, fmt.Errorf("Failed to get note information: %w", err)
	}

	objectIdStr := "note_obj_" + base64.RawURLEncoding.EncodeToString(info.ObjectID)

	decKey, err := userEnc.DecryptData(info.Key, nil)

	if err != nil {
		return false, fmt.Errorf("Failed to decrypt note key: %w", err)
	}

	if len(decKey) != 32 {
		return false, fmt.Errorf("Key is of incorrect length: %w", err)
	}

	if len(info.Iv) != 12 {
		return false, fmt.Errorf("IV is of incorrect length: %w", err)
	}

	noteKey := [32]byte{}
	iv := [12]byte{}

	copy(noteKey[:], decKey)
	copy(iv[:], info.Iv)

	return s.readFromBucket(ctx, noteKey, iv, objectIdStr, output)
}

func (s *S3FileStore) GetPlugin(
	ctx context.Context,
	output io.Writer, pluginName string,
	userId int64, userEnc *keys.SelectingEncrypter,
	q *queries.Queries,
) (bool, error) {
	info, err := q.GetPluginInfo(ctx, userId, pluginName)

	if err != nil {
		return false, fmt.Errorf("Failed to get plugin information: %w", err)
	}

	objectIdStr := "plugin_obj_" + base64.RawURLEncoding.EncodeToString(info.ObjectID)

	decKey, err := userEnc.DecryptData(info.Key, nil)

	if err != nil {
		return false, fmt.Errorf("Failed to decrypt plugin key: %w", err)
	}

	if len(decKey) != 32 {
		return false, fmt.Errorf("Key is of incorrect length: %w", err)
	}

	if len(info.Iv) != 12 {
		return false, fmt.Errorf("IV is of incorrect length: %w", err)
	}

	pluginKey := [32]byte{}
	iv := [12]byte{}

	copy(pluginKey[:], decKey)
	copy(iv[:], info.Iv)

	w, err := s.readFromBucket(ctx, pluginKey, iv, objectIdStr, output)

	if err != nil {
		return w, err
	}

	return w, err
}

func (s *S3FileStore) getNoteObjectId(objectId []byte) string {
	return "note_obj_" + base64.RawURLEncoding.EncodeToString(objectId)
}

func (s *S3FileStore) DeleteNote(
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

func (s *S3FileStore) DeletePlugin(
	ctx context.Context,
	pluginName string,
	userId int64, userEnc *keys.SelectingEncrypter,
	q *queries.Queries,
) error {
	info, err := q.GetPluginInfo(ctx, userId, pluginName)

	if err != nil {
		return fmt.Errorf("Failed to get plugin information: %w", err)
	}

	objectIdStr := "plugin_obj_" + base64.RawURLEncoding.EncodeToString(info.ObjectID)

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

func (s *S3FileStore) DirectDeleteNote(objectId []byte) {
	key := s.getNoteObjectId(objectId)
	s.deleteChan <- key
}
