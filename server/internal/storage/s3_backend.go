package storage

import (
	"bytes"
	"context"
	"errors"
	"fmt"
	"io"
	"sync"

	"github.com/aws/aws-sdk-go-v2/aws"
	"github.com/aws/aws-sdk-go-v2/service/s3"
	"github.com/aws/aws-sdk-go-v2/service/s3/types"
)

type S3Backend struct {
	client  *s3.Client
	bucket  string
	bufPool sync.Pool
}

func NewS3Backend(cfg aws.Config, bucket string) StorageBackend {
	return &S3Backend{
		client: s3.NewFromConfig(cfg),
		bucket: bucket,
		bufPool: sync.Pool{
			New: func() any {
				return bytes.NewBuffer(make([]byte, 10*MB))
			},
		},
	}
}

func (s *S3Backend) WriteFile(ctx context.Context, file io.Reader, fileName string) error {
	buf := s.bufPool.Get().(*bytes.Buffer)

	idInfo, err := s.client.CreateMultipartUpload(ctx, &s3.CreateMultipartUploadInput{
		Bucket: &s.bucket,
		Key:    &fileName,
	})

	if err != nil {
		return fmt.Errorf("Failed to start multi-part upload")
	}

	partNumber := int32(1)

	abortUpload := func() error {
		_, err := s.client.AbortMultipartUpload(ctx, &s3.AbortMultipartUploadInput{
			Bucket:   &s.bucket,
			Key:      &fileName,
			UploadId: idInfo.UploadId,
		})

		if err != nil {
			return fmt.Errorf("Failed to abort upload: %w", err)
		}

		return nil
	}

	parts := types.CompletedMultipartUpload{}

	for {
		buf.Reset()

		n, err := io.CopyN(buf, file, 8*MB)

		if err != nil && !errors.Is(err, io.EOF) {
			return errors.Join(
				fmt.Errorf("Failed to read from input: %w", err),
				abortUpload(),
			)
		}

		if n == 0 {
			break
		}

		cl := int64(buf.Len())
		p := aws.Int32(partNumber)

		info, err := s.client.UploadPart(ctx, &s3.UploadPartInput{
			Bucket:        &s.bucket,
			Key:           &fileName,
			UploadId:      idInfo.UploadId,
			PartNumber:    p,
			Body:          buf,
			ContentLength: &cl,
		})

		if err != nil {
			return errors.Join(
				fmt.Errorf("Failed to upload part: %w", err),
				abortUpload(),
			)
		}

		parts.Parts = append(parts.Parts, types.CompletedPart{
			ETag:       info.ETag,
			PartNumber: p,
		})

		partNumber++

		if n != 8*MB {
			break
		}
	}

	_, err = s.client.CompleteMultipartUpload(ctx, &s3.CompleteMultipartUploadInput{
		Bucket:          &s.bucket,
		Key:             &fileName,
		UploadId:        idInfo.UploadId,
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

func (s *S3Backend) ReadFile(ctx context.Context, file io.Writer, fileName string) error {
	f, err := s.client.GetObject(ctx, &s3.GetObjectInput{
		Bucket: &s.bucket,
		Key:    &fileName,
	})

	if err != nil {
		return fmt.Errorf("Failed to get object: %w", err)
	}

	defer f.Body.Close()

	_, err = io.Copy(file, f.Body)

	if err != nil {
		return fmt.Errorf("Failed to read data: %w", err)
	}

	return nil
}

func (s *S3Backend) DeleteFile(ctx context.Context, fileName string) error {
	_, err := s.client.DeleteObject(ctx, &s3.DeleteObjectInput{
		Bucket: &s.bucket,
		Key:    &fileName,
	})

	return err
}
