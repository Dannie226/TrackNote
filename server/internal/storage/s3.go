package storage

import (
	"compress/gzip"
	"context"
	"crypto/rand"
	"encoding/base64"
	"errors"
	"fmt"
	"io"

	"github.com/Dannie226/TrackNote/server/internal/keys"
	"github.com/Dannie226/TrackNote/server/internal/queries"
	"github.com/aws/aws-sdk-go-v2/aws"
	"github.com/aws/aws-sdk-go-v2/service/s3"
	"github.com/jackc/pgx/v5"
)

type S3FileStore struct {
	client *s3.Client
	bucket *string
}

func NewFileStore(cfg aws.Config, bucket string) *S3FileStore {
	client := s3.NewFromConfig(cfg)

	return &S3FileStore{
		client: client,
		bucket: aws.String(bucket),
	}
}

func (s *S3FileStore) StoreFile(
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
		objectId := make([]byte, 256)

		rand.Read(objectId)

		encKey := userEnc.EncryptRawData(noteKey[:])

		err = q.CreateNoteInfo(ctx, queries.CreateNoteInfoParams{
			NoteKey:  encKey,
			NoteIv:   iv[:],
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

		decKey, err := userEnc.DecryptData(noteInfo.NoteKey, nil)

		if err != nil {
			return fmt.Errorf("Failed to decrypt note key: %w", err)
		}

		if len(decKey) != 32 {
			return fmt.Errorf("Decrypted key length is not 32")
		}

		if len(noteInfo.NoteIv) != 12 {
			return fmt.Errorf("Note IV length is not 12")
		}

		copy(noteKey[:], decKey)
		copy(iv[:], noteInfo.NoteIv)

		objectId = noteInfo.ObjectID
	}

	pipeRead, pipeWrite := io.Pipe()

	enc, err := NewEncrypter(pipeWrite, noteKey, iv)

	if err != nil {
		return fmt.Errorf("Failed to create data encrypter: %w", err)
	}

	// Error can be ignored because best compression is a
	// valid level
	w, _ := gzip.NewWriterLevel(enc, gzip.BestCompression)

	objectIdStr := base64.RawURLEncoding.EncodeToString(objectId[:])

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
		Key:    &objectIdStr,
		Body:   pipeRead,
	})

	if ferr, ok := <-errCh; ok {
		return fmt.Errorf("Failed to read input file: %w", ferr)
	}

	if err != nil {
		return fmt.Errorf("Failed to create s3 object: %w", err)
	}

	return nil
}

func (s *S3FileStore) GetNote(
	ctx context.Context,
	file io.Writer, fileName string,
	userId int64, userEnc *keys.SelectingEncrypter,
	q *queries.Queries,
) (bool, error) {
	nameHash := userEnc.GetDataHash([]byte(fileName))

	info, err := q.GetNoteInfo(ctx, userId, nameHash)

	if err != nil {
		return false, fmt.Errorf("Failed to get note information: %w", err)
	}

	objectIdStr := base64.RawURLEncoding.EncodeToString(info.ObjectID)

	noteKey, err := userEnc.DecryptData(info.NoteKey, nil)

	if err != nil {
		return false, fmt.Errorf("Failed to decrypt note key: %w", err)
	}

	out, err := s.client.GetObject(ctx, &s3.GetObjectInput{
		Bucket: s.bucket,
		Key:    &objectIdStr,
	})

	if err != nil {
		return false, fmt.Errorf("Failed to get object from S3: %w", err)
	}

	dec, err := NewDecrypter(out.Body, [32]byte(noteKey), [12]byte(info.NoteIv))

	if err != nil {
		return false, fmt.Errorf("Failed to create object decrypter: %w", err)
	}

	r, err := gzip.NewReader(dec)

	if err != nil {
		return false, fmt.Errorf("Failed to create new GZIP reader: %w", err)
	}

	_, err = io.Copy(file, r)
	cerr := out.Body.Close()

	if err != nil {
		err = fmt.Errorf("Failed to read data from S3: %w", err)
	}

	if cerr != nil {
		cerr = fmt.Errorf("Failed to close S3 response body: %w", err)
	}

	return true, errors.Join(err, cerr)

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

	objectIdStr := base64.RawURLEncoding.EncodeToString(info.ObjectID)

	rows, err := q.DeleteNote(ctx, info.ID)

	if err != nil {
		return fmt.Errorf("Failed to delete note: %w", err)
	}

	if rows != 1 {
		return fmt.Errorf("Failed to delete note: no rows found")
	}

	_, err = s.client.DeleteObject(ctx, &s3.DeleteObjectInput{
		Bucket: s.bucket,
		Key:    &objectIdStr,
	})

	if err != nil {
		return fmt.Errorf("Failed to remove note from S3: %w", err)
	}

	return nil
}
