package routes_test

import (
	"bytes"
	"context"
	"crypto/rand"
	"encoding/base64"
	"log/slog"
	"math/big"
	"net/http"
	"os"
	"slices"
	"testing"
	"time"

	"github.com/Dannie226/TrackNote/server/internal/keys"
	"github.com/Dannie226/TrackNote/server/internal/middleware"
	"github.com/Dannie226/TrackNote/server/internal/queries"
	"github.com/Dannie226/TrackNote/server/internal/routes"
	"github.com/Dannie226/TrackNote/server/internal/storage"
	testhelp "github.com/Dannie226/TrackNote/server/internal/test_help"
	"github.com/jackc/pgx/v5"
	"github.com/jackc/pgx/v5/pgxpool"
	"github.com/stretchr/testify/require"

	"github.com/golang-migrate/migrate/v4"
	_ "github.com/golang-migrate/migrate/v4/database/pgx/v5"
	_ "github.com/golang-migrate/migrate/v4/source/file"
)

type resources struct {
	pool      *pgxpool.Pool
	manager   *keys.KeyManager
	storage   *storage.FileStore
	logger    *slog.Logger
	creator   *testhelp.UserCreator
	globalEnc *keys.SelectingEncrypter
	clean     func()
}

func getResources(require *require.Assertions) *resources {
	r := &resources{}
	conn, err := pgx.Connect(context.Background(), "postgres://postgres:@/?host=/var/run/postgresql")

	require.Nil(err, "Failed to create db connection")

	i := big.Int{}
	i.SetInt64(10)
	p := big.Int{}
	p.SetInt64(100)

	i.Exp(&i, &p, nil)

	n, _ := rand.Int(rand.Reader, &i)

	idStr := n.Text(10)

	conn.Exec(context.Background(), "create database tmp_db_"+idStr+";")

	hadErr := true
	delFunc := func() {
		if !hadErr {
			hadErr = true
			return
		}

		conn, err := pgx.Connect(context.Background(), "postgres://postgres:@/?host=/var/run/postgresql")
		if err != nil {
			panic(err)
		}

		conn.Exec(context.Background(), "drop database tmp_db_"+idStr+";")
	}

	r.clean = delFunc

	defer delFunc()

	conn.Close(context.Background())

	connStr := "postgres:@/tmp_db_" + idStr + "?host=/var/run/postgresql"

	m, err := migrate.New(
		"file://./migrations/",
		"pgx5://"+connStr)
	require.Nil(err, "Failed to create migration instance")

	err = m.Up()
	require.Nil(err, "Failed to migrate database")

	serr, derr := m.Close()
	require.Nil(serr, "Failed to close migration source")
	require.Nil(derr, "Failed to close db connection")

	pool, err := pgxpool.New(context.Background(), "postgres://"+connStr+"&pool_max_conns=16")
	require.Nil(err, "Failed to create database pool")
	r.pool = pool

	kek := make([]byte, 32)
	rand.Read(kek)

	manager, err := keys.NewKeyManager(pool, kek)
	require.Nil(err, "Failed to create key manager")
	r.manager = manager

	global, err := manager.GetSelectingEncrypter(context.Background(), "global")
	require.Nil(err, "Failed to create global encrypter")
	r.globalEnc = global

	tmpDir, err := os.MkdirTemp("test_tmp", "")
	require.Nil(err, "Failed to create temporary storage directory")

	backend := storage.NewFileBackend(tmpDir)
	strg := storage.NewFileStore(backend)
	r.storage = strg

	r.logger = slog.New(slog.NewJSONHandler(os.Stdout, nil))

	r.creator = testhelp.NewUserCreator(global, manager)

	hadErr = false

	return r
}

func TestCopyOwned(t *testing.T) {
	require := require.New(t)

	r := getResources(require)

	pool := r.pool
	manager := r.manager
	storage := r.storage
	logger := r.logger
	global := r.globalEnc

	defer r.clean()
	defer pool.Close()

	info, err := r.creator.CreateUser(context.Background(), queries.New(pool), "testy_user_69", "testing696", "testing@testing.test")
	require.Nil(err, "Failed to create mock user")

	usel, err := manager.GetUserEncrypter(nil, info.UserID)
	require.Nil(err, "Failed to create mock user encrypter")

	conn, err := pool.Acquire(context.Background())
	require.Nil(err, "Failed to acquire note storage connection")

	c, _ := context.WithTimeout(context.Background(), 10*time.Second)

	err = storage.StoreNote(
		c,
		bytes.NewReader([]byte("Hello there")),
		"test_file.txt",
		info.UserID, usel, queries.New(conn),
	)

	conn.Release()

	require.Nil(err, "Failed to create mock note file")

	c, _ = context.WithTimeout(context.Background(), 10*time.Second)
	tx, err := pool.Begin(c)
	require.Nil(err, "Failed to create mock transaction")

	defer tx.Rollback(context.Background())

	ctx, _ := context.WithTimeout(context.Background(), 20*time.Second)

	ctx = middleware.AddLogger(ctx, logger)
	ctx = middleware.AddSQLInfo(ctx, &middleware.SqlInfo{
		Pool:     pool,
		Tx:       tx,
		Readonly: false,
	})
	ctx = middleware.AddKeyManager(ctx, manager)
	ctx = middleware.AddAuthInfo(ctx, &middleware.AuthInfo{
		UserId:         info.UserID,
		GlobalSelector: global,
		UserSelector:   usel,
	})

	body := bytes.NewReader([]byte(`{"file_name":"test_file.txt","copy_name":"test2_file.txt"}`))
	w := testhelp.NewResponseWriter()
	req, err := http.NewRequestWithContext(ctx, "POST", "/notes/copy_owned", body)

	require.Nil(err, "Failed to create mock request")

	handler := routes.CopyOwnedNote(storage)

	handler.ServeHTTP(w, req)
	tx.Rollback(context.Background())

	require.Equal(200, w.StatusCode, "Request failed")
	orig := bytes.NewBuffer(nil)
	cp := bytes.NewBuffer(nil)

	err = storage.GetNote(context.Background(), orig, "test_file.txt", info.UserID, usel, queries.New(pool))
	require.Nil(err, "Failed to get original note")
	err = storage.GetNote(context.Background(), cp, "test2_file.txt", info.UserID, usel, queries.New(pool))
	require.Nil(err, "Failed to get copied note")

	require.True(slices.Equal(orig.Bytes(), cp.Bytes()), "Coping didn't have exact same file on either end: %s vs %s", string(orig.Bytes()), string(cp.Bytes()))
}

func TestCopyShared(t *testing.T) {
	require := require.New(t)

	r := getResources(require)

	pool := r.pool
	manager := r.manager
	storage := r.storage
	logger := r.logger
	global := r.globalEnc

	defer r.clean()
	defer pool.Close()

	conn, err := pool.Acquire(context.Background())
	require.Nil(err, "Failed to acquire mock info connection")

	q := queries.New(conn)
	defer conn.Release()

	ownerInfo, err := r.creator.CreateUser(context.Background(), q, "testy_user_69", "testing696", "testing@testing.test")
	require.Nil(err, "Failed to create mock note owner")

	osel, err := manager.GetUserEncrypter(nil, ownerInfo.UserID)
	require.Nil(err, "Failed to create mock owner selecter")

	sharedInfo, err := r.creator.CreateUser(context.Background(), q, "testy_user_96", "testing969", "bettertester@besting.test")
	require.Nil(err, "Failed to create mock share user")

	ssel, err := manager.GetUserEncrypter(nil, sharedInfo.UserID)
	require.Nil(err, "Failed to create mock share selecter")

	c, _ := context.WithTimeout(context.Background(), 10*time.Second)

	err = storage.StoreNote(
		c,
		bytes.NewReader([]byte("Hello there")),
		"test_file.txt",
		ownerInfo.UserID, osel, q,
	)

	require.Nil(err, "Failed to create mock note file")

	id, err := q.GetNoteID(c, ownerInfo.UserID, osel.GetDataHash([]byte("test_file.txt")))
	require.Nil(err, "Failed to get newly created note id")

	err = q.AddNoteSharedWith(c, id, sharedInfo.UserID, queries.PermissionLevelViewer)
	require.Nil(err, "Failed to share note")

	conn.Release()

	c, _ = context.WithTimeout(context.Background(), 10*time.Second)
	tx, err := pool.Begin(c)
	require.Nil(err, "Failed to create mock transaction")

	defer tx.Rollback(context.Background())

	ctx, _ := context.WithTimeout(context.Background(), 20*time.Second)

	ctx = middleware.AddLogger(ctx, logger)
	ctx = middleware.AddSQLInfo(ctx, &middleware.SqlInfo{
		Pool:     pool,
		Tx:       tx,
		Readonly: false,
	})
	ctx = middleware.AddKeyManager(ctx, manager)
	ctx = middleware.AddAuthInfo(ctx, &middleware.AuthInfo{
		UserId:         sharedInfo.UserID,
		GlobalSelector: global,
		UserSelector:   ssel,
	})

	body := bytes.NewReader([]byte(`{"file_name":"test_file.txt","owner": "testing@testing.test","copy_name":"test2_file.txt"}`))
	w := testhelp.NewResponseWriter()
	req, err := http.NewRequestWithContext(ctx, "POST", "/notes/copy_shared", body)

	require.Nil(err, "Failed to create mock request")

	handler := routes.CopySharedNote(storage)

	handler.ServeHTTP(w, req)
	tx.Rollback(context.Background())

	require.Equal(200, w.StatusCode, "Request failed")
	orig := bytes.NewBuffer(nil)
	cp := bytes.NewBuffer(nil)

	err = storage.GetNote(context.Background(), orig, "test_file.txt", ownerInfo.UserID, osel, queries.New(pool))
	require.Nil(err, "Failed to get original note")
	err = storage.GetNote(context.Background(), cp, "test2_file.txt", sharedInfo.UserID, ssel, queries.New(pool))
	require.Nil(err, "Failed to get copied note")

	require.True(slices.Equal(orig.Bytes(), cp.Bytes()), "Coping didn't have exact same file on either end: %s vs %s", string(orig.Bytes()), string(cp.Bytes()))
}

func TestCopyPublic(t *testing.T) {
	require := require.New(t)

	r := getResources(require)

	pool := r.pool
	manager := r.manager
	storage := r.storage
	logger := r.logger
	global := r.globalEnc

	defer r.clean()
	defer pool.Close()

	conn, err := pool.Acquire(context.Background())
	require.Nil(err, "Failed to acquire mock info connection")

	q := queries.New(conn)
	defer conn.Release()

	ownerInfo, err := r.creator.CreateUser(context.Background(), q, "testy_user_69", "testing696", "testing@testing.test")
	require.Nil(err, "Failed to create mock note owner")

	osel, err := manager.GetUserEncrypter(nil, ownerInfo.UserID)
	require.Nil(err, "Failed to create mock owner selecter")

	sharedInfo, err := r.creator.CreateUser(context.Background(), q, "testy_user_96", "testing969", "bettertester@besting.test")
	require.Nil(err, "Failed to create mock share user")

	ssel, err := manager.GetUserEncrypter(nil, sharedInfo.UserID)
	require.Nil(err, "Failed to create mock share selecter")

	c, _ := context.WithTimeout(context.Background(), 10*time.Second)

	err = storage.StoreNote(
		c,
		bytes.NewReader([]byte("Hello there")),
		"test_file.txt",
		ownerInfo.UserID, osel, q,
	)

	require.Nil(err, "Failed to create mock note file")

	id, err := q.GetNoteID(c, ownerInfo.UserID, osel.GetDataHash([]byte("test_file.txt")))
	require.Nil(err, "Failed to get newly created note id")

	pubId := make([]byte, 64)
	rand.Read(pubId)

	idStr := base64.RawURLEncoding.EncodeToString(pubId)

	err = q.PublishNote(c, id, idStr)
	require.Nil(err, "Failed to publish note")

	conn.Release()

	c, _ = context.WithTimeout(context.Background(), 10*time.Second)
	tx, err := pool.Begin(c)
	require.Nil(err, "Failed to create mock transaction")

	defer tx.Rollback(context.Background())

	ctx, _ := context.WithTimeout(context.Background(), 20*time.Second)

	ctx = middleware.AddLogger(ctx, logger)
	ctx = middleware.AddSQLInfo(ctx, &middleware.SqlInfo{
		Pool:     pool,
		Tx:       tx,
		Readonly: false,
	})
	ctx = middleware.AddKeyManager(ctx, manager)
	ctx = middleware.AddAuthInfo(ctx, &middleware.AuthInfo{
		UserId:         sharedInfo.UserID,
		GlobalSelector: global,
		UserSelector:   ssel,
	})

	body := bytes.NewReader([]byte(`{"public_id":"` + idStr + `","copy_name":"test2_file.txt"}`))
	w := testhelp.NewResponseWriter()
	req, err := http.NewRequestWithContext(ctx, "POST", "/notes/copy_public", body)

	require.Nil(err, "Failed to create mock request")

	handler := routes.CopyPublicNote(storage)

	handler.ServeHTTP(w, req)
	tx.Rollback(context.Background())

	require.Equal(200, w.StatusCode, "Request failed")
	orig := bytes.NewBuffer(nil)
	cp := bytes.NewBuffer(nil)

	err = storage.GetNote(context.Background(), orig, "test_file.txt", ownerInfo.UserID, osel, queries.New(pool))
	require.Nil(err, "Failed to get original note")
	err = storage.GetNote(context.Background(), cp, "test2_file.txt", sharedInfo.UserID, ssel, queries.New(pool))
	require.Nil(err, "Failed to get copied note")

	require.True(slices.Equal(orig.Bytes(), cp.Bytes()), "Coping didn't have exact same file on either end: %s vs %s", string(orig.Bytes()), string(cp.Bytes()))
}

func TestMain(m *testing.M) {
	err := os.Chdir(os.Args[3])

	if err != nil {
		panic(err)
	}

	os.Exit(m.Run())
}
