package storage

import (
	"context"
	"errors"
	"fmt"
	"io"
	"os"
)

type FileBackend struct {
	rootDir string
}

func NewFileBackend(rootDir string) StorageBackend {
	return &FileBackend{
		rootDir: rootDir,
	}
}

func (f *FileBackend) WriteFile(ctx context.Context, file io.Reader, fileName string) error {
	outFile, err := os.Create(f.rootDir + "/" + fileName)

	if err != nil {
		return fmt.Errorf("Failed to create file: %w", err)
	}

	_, err = io.Copy(outFile, file)

	if err != nil {
		return fmt.Errorf("Failed to write file: %w", err)
	}

	return nil
}

func (f *FileBackend) ReadFile(ctx context.Context, file io.Writer, fileName string) error {
	inFile, err := os.Open(f.rootDir + "/" + fileName)

	if err != nil {
		return fmt.Errorf("Failed to open file: %w", err)
	}

	_, err = io.Copy(file, inFile)

	if err != nil {
		return fmt.Errorf("Failed to read file: %w", err)
	}

	return nil
}

func (f *FileBackend) DeleteFile(ctx context.Context, fileName string) error {
	err := os.Remove(f.rootDir + "/" + fileName)

	if err != nil && !errors.Is(err, os.ErrNotExist) {
		return fmt.Errorf("Failed to delete file: %w", err)
	}

	return nil
}
