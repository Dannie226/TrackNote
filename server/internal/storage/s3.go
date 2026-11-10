package storage

import (
	"bytes"
	"compress/gzip"
	"context"
	"crypto/rand"
	"crypto/sha256"
	"encoding/base64"
	"errors"
	"fmt"
	"io"
	"sync"

	"github.com/Dannie226/TrackNote/server/internal/keys"
	"github.com/Dannie226/TrackNote/server/internal/queries"
	"github.com/aws/aws-sdk-go-v2/aws"
	"github.com/aws/aws-sdk-go-v2/service/s3"
	"github.com/aws/aws-sdk-go-v2/service/s3/types"
	"github.com/jackc/pgx/v5"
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
	client *s3.Client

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

func (s *S3FileStore) getNoteObjectId(objectId []byte) string {
	return "note_obj_" + base64.RawURLEncoding.EncodeToString(objectId)
}

func (s *S3FileStore) getPluginObjectId(objectId []byte) string {
	return "plugin_obj_" + base64.RawURLEncoding.EncodeToString(objectId)
}

var writePool sync.Pool = sync.Pool{
	New: func() any {
		return bytes.NewBuffer(make([]byte, 10*MB))
	},
}

func (s *S3FileStore) writeToBucket(
	ctx context.Context,
	key [32]byte, iv [12]byte,
	objectID string, file io.Reader,
) error {
	buf := writePool.Get().(*bytes.Buffer)
	defer writePool.Put(buf)

	enc, err := NewEncrypter(buf, key, iv)

	if err != nil {
		return fmt.Errorf("Failed to create data encrypter: %w", err)
	}

	// Error can be ignored because best compression is a
	// valid level
	w, _ := gzip.NewWriterLevel(enc, gzip.BestCompression)

	uploadIdInfo, err := s.client.CreateMultipartUpload(ctx, &s3.CreateMultipartUploadInput{
		Bucket: s.bucket,
		Key:    &objectID,
	})

	if err != nil {
		return fmt.Errorf("Failed to start multipart upload: %w", err)
	}

	partNum := int32(1)

	abortUpload := func() error {
		_, err := s.client.AbortMultipartUpload(ctx, &s3.AbortMultipartUploadInput{
			Bucket:   s.bucket,
			Key:      &objectID,
			UploadId: uploadIdInfo.UploadId,
		})

		if err != nil {
			return fmt.Errorf("Failed to abort upload: %w", err)
		}

		return nil
	}

	parts := types.CompletedMultipartUpload{}

	for {
		buf.Reset()
		n, err := io.CopyN(w, file, 8*MB)

		if err != nil && !errors.Is(err, io.EOF) {
			return errors.Join(
				fmt.Errorf("Failed to read from input: %w", err),
				abortUpload(),
			)
		}

		if err != nil {
			err := w.Close()

			if err != nil {
				return errors.Join(
					fmt.Errorf("Failed to close gzip: %w", err),
					abortUpload(),
				)
			}

			err = enc.Close()

			if err != nil {
				return errors.Join(
					fmt.Errorf("Failed to close encrypter: %w", err),
					abortUpload(),
				)
			}
		}

		cl := int64(buf.Len())

		info, err := s.client.UploadPart(ctx, &s3.UploadPartInput{
			Bucket:        s.bucket,
			Key:           &objectID,
			UploadId:      uploadIdInfo.UploadId,
			PartNumber:    &partNum,
			Body:          buf,
			ContentLength: &cl,
		})

		if err != nil {
			_, aerr := s.client.AbortMultipartUpload(ctx, &s3.AbortMultipartUploadInput{
				Bucket:   s.bucket,
				Key:      &objectID,
				UploadId: uploadIdInfo.UploadId,
			})

			if aerr != nil {
				aerr = fmt.Errorf("Failed to abort upload: %w", aerr)
			}

			return errors.Join(
				fmt.Errorf("Failed to upload part: %w", err),
				aerr,
			)
		}

		p := new(int32)
		*p = partNum

		parts.Parts = append(parts.Parts, types.CompletedPart{
			ETag:       info.ETag,
			PartNumber: p,
		})

		if n != 8*MB {
			break
		}

		partNum++
	}

	_, err = s.client.CompleteMultipartUpload(ctx, &s3.CompleteMultipartUploadInput{
		Bucket:          s.bucket,
		Key:             &objectID,
		UploadId:        uploadIdInfo.UploadId,
		MultipartUpload: &parts,
	})

	if err != nil {
		return errors.Join(
			fmt.Errorf("Failed to complete upload: %w", err),
			abortUpload(),
		)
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

	objectIdStr := s.getNoteObjectId(objectId)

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

	defer out.Body.Close()

	dec, err := NewDecrypter(out.Body, key, iv)

	if err != nil {
		return false, fmt.Errorf("Failed to create object decrypter: %w", err)
	}

	r, err := gzip.NewReader(dec)

	if err != nil {
		return false, fmt.Errorf("Failed to create new GZIP reader: %w", err)
	}

	_, err = io.Copy(output, r)

	if err != nil {
		return true, fmt.Errorf("Failed to read data from S3: %w", err)
	}

	return true, nil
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

	objectIdStr := s.getNoteObjectId(info.ObjectID)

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

	objectIdStr := s.getPluginObjectId(info.ObjectID)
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

func (s *S3FileStore) copyObject(
	ctx context.Context,
	srcObject string, dstObject string,
	srcKey [32]byte, srcIV [12]byte,
	dstKey [32]byte, dstIV [12]byte,
) error {
	buf := writePool.Get().(*bytes.Buffer)
	defer writePool.Put(buf)

	enc, err := NewEncrypter(buf, dstKey, dstIV)

	if err != nil {
		return fmt.Errorf("Failed to create destination encrypter: %w", err)
	}

	// Error can be ignored because best compression is a
	// valid level
	w, _ := gzip.NewWriterLevel(enc, gzip.BestCompression)

	uploadIdInfo, err := s.client.CreateMultipartUpload(ctx, &s3.CreateMultipartUploadInput{
		Bucket: s.bucket,
		Key:    &dstObject,
	})

	if err != nil {
		return fmt.Errorf("Failed to start multipart upload: %w", err)
	}

	partNum := int32(1)

	abortUpload := func() error {
		_, err := s.client.AbortMultipartUpload(ctx, &s3.AbortMultipartUploadInput{
			Bucket:   s.bucket,
			Key:      &dstObject,
			UploadId: uploadIdInfo.UploadId,
		})

		if err != nil {
			return fmt.Errorf("Failed to abort upload: %w", err)
		}

		return nil
	}

	parts := types.CompletedMultipartUpload{}

	src, err := s.client.GetObject(ctx, &s3.GetObjectInput{
		Bucket: s.bucket,
		Key:    &srcObject,
	})

	if err != nil {
		return errors.Join(
			fmt.Errorf("Failed to start object read from S3: %w", err),
			abortUpload(),
		)
	}

	defer src.Body.Close()

	dec, err := NewDecrypter(src.Body, srcKey, srcIV)

	if err != nil {
		return fmt.Errorf("Failed to create source decrypter: %w", err)
	}

	r, err := gzip.NewReader(dec)

	if err != nil {
		return fmt.Errorf("Failed to create new GZIP reader: %w", err)
	}

	for {
		buf.Reset()
		n, err := io.CopyN(w, r, 8*MB)

		if err != nil && !errors.Is(err, io.EOF) {
			return errors.Join(
				fmt.Errorf("Failed to read from source object: %w", err),
				abortUpload(),
			)
		}

		if err != nil {
			err := w.Close()

			if err != nil {
				return errors.Join(
					fmt.Errorf("Failed to close gzip: %w", err),
					abortUpload(),
				)
			}

			err = enc.Close()

			if err != nil {
				return errors.Join(
					fmt.Errorf("Failed to close encrypter: %w", err),
					abortUpload(),
				)
			}
		}

		cl := int64(buf.Len())

		info, err := s.client.UploadPart(ctx, &s3.UploadPartInput{
			Bucket:        s.bucket,
			Key:           &dstObject,
			UploadId:      uploadIdInfo.UploadId,
			PartNumber:    &partNum,
			Body:          buf,
			ContentLength: &cl,
		})

		if err != nil {
			return errors.Join(
				fmt.Errorf("Failed to upload part: %w", err),
				abortUpload(),
			)
		}

		p := new(int32)
		*p = partNum

		parts.Parts = append(parts.Parts, types.CompletedPart{
			ETag:       info.ETag,
			PartNumber: p,
		})

		if n != 8*MB {
			break
		}

		partNum++
	}

	_, err = s.client.CompleteMultipartUpload(ctx, &s3.CompleteMultipartUploadInput{
		Bucket:          s.bucket,
		Key:             &dstObject,
		UploadId:        uploadIdInfo.UploadId,
		MultipartUpload: &parts,
	})

	if err != nil {
		return errors.Join(
			fmt.Errorf("Failed to complete upload: %w", err),
			abortUpload(),
		)
	}

	return nil
}

func (s *S3FileStore) CopyNote(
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
	var objectId [256]byte

	rand.Read(dstKey[:])
	rand.Read(dstIv[:])
	rand.Read(objectId[:])

	newEncName, newNameHash := recvEnc.EncryptData([]byte(copyName))

	dstId := s.getNoteObjectId(objectId[:])
	srcId := s.getNoteObjectId(info.ObjectID)

	err = q.CreateNoteInfo(ctx, queries.CreateNoteInfoParams{
		Key:      dstKey[:],
		Iv:       dstIv[:],
		Owner:    recvId,
		Name:     newEncName,
		NameHash: newNameHash,
		ObjectID: objectId[:],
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

func (s *S3FileStore) DirectDeleteNote(objectId []byte) {
	key := s.getNoteObjectId(objectId)
	s.deleteChan <- key
}

func (s *S3FileStore) DirectDeletePlugin(objectId []byte) {
	key := s.getPluginObjectId(objectId)
	s.deleteChan <- key
}
