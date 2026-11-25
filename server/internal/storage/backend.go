package storage

import (
	"context"
	"io"
)

type StorageBackend interface {
	WriteFile(ctx context.Context, file io.Reader, fileName string) error
	ReadFile(ctx context.Context, file io.Writer, fileName string) error
	DeleteFile(ctx context.Context, fileName string) error
}
