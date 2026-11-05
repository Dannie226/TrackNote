package keys

import (
	"context"
	"crypto/aes"
	"crypto/cipher"
	"crypto/hmac"
	"crypto/rand"
	"crypto/sha256"
	"crypto/subtle"
	"errors"
	"fmt"
	"hash"
	"sync"
	"sync/atomic"
	"time"
	"weak"

	"github.com/Dannie226/TrackNote/server/internal/queries"
	"github.com/jackc/pgx/v5"
	"github.com/jackc/pgx/v5/pgxpool"
)

type keyType uint32

const (
	Encryption keyType = 1
	HMAC       keyType = 2
)

func getKeyLength(t keyType) int {
	switch t {
	case Encryption:
		// Using AES-256-CBC
		return 256 / 8

	case HMAC:
		// Using SHA-512
		return 512 / 8

	default:
		panic("Unknown key type given")
	}
}

type keyItem struct {
	key    []byte
	ID     int64
	expiry *atomic.Int64
}

type KeyManager struct {
	m         sync.RWMutex
	cache     map[string]keyItem
	keyCipher cipher.Block
	keyHMAC   hash.Hash
	pool      *pgxpool.Pool
}

func runJanitor(w weak.Pointer[KeyManager]) {
	go (func() {
		for {
			time.Sleep(1 * time.Hour)

			m := w.Value()

			if m == nil {
				return
			}

			m.m.Lock()
			now := time.Now().Unix()

			for n, k := range m.cache {
				if k.expiry.Load() <= now {
					delete(m.cache, n)
				}
			}

			m.m.Unlock()
		}
	})()
}

func NewKeyManager(pool *pgxpool.Pool, kek []byte) (*KeyManager, error) {
	block, err := aes.NewCipher(kek)

	if err != nil {
		return nil, fmt.Errorf("Failed to create AES cipher: %w", err)
	}

	m := &KeyManager{
		m:         sync.RWMutex{},
		cache:     make(map[string]keyItem),
		keyCipher: block,
		keyHMAC:   hmac.New(sha256.New, kek),
		pool:      pool,
	}

	// Janitor goroutine
	// Should only be one key manager, so
	// I am not super worried about resource
	// leakage
	// However, I am using a weak reference just
	// so that way the janitor routine doesn't
	// continue running... eventually...
	runJanitor(weak.Make(m))

	return m, nil
}

func (m *KeyManager) CreateKey(ctx context.Context, q *queries.Queries, name string, t keyType) (int64, error) {
	m.m.Lock()
	defer m.m.Unlock()

	hasKey, err := q.HasKey(ctx, name)

	if err != nil {
		return 0, fmt.Errorf("Failed to check if key exists: %w", err)
	}

	if hasKey {
		return 0, fmt.Errorf("Key \"%s\" already exists", name)
	}

	exp := time.Now().Add(30 * time.Minute).Unix()

	keyLen := getKeyLength(t)
	hashNonceSize := m.keyHMAC.Size() + m.keyCipher.BlockSize()

	key := make([]byte, hashNonceSize+keyLen)
	cachedKey := make([]byte, keyLen)

	// Fill nonce and key
	rand.Read(key[m.keyHMAC.Size():])

	copy(cachedKey, key[hashNonceSize:])

	m.keyHMAC.Reset()
	// Write nonce and key into hmac
	m.keyHMAC.Write(key[m.keyHMAC.Size():])

	// Write the HMAC sum into the start of the key
	m.keyHMAC.Sum(key[:0])

	enc := cipher.NewCBCEncrypter(m.keyCipher, key[m.keyHMAC.Size():hashNonceSize])

	enc.CryptBlocks(key[hashNonceSize:], key[hashNonceSize:])

	id, err := q.AddKey(ctx, name, key)

	if err != nil {
		return 0, fmt.Errorf("Failed to add key to database: %w", err)
	}

	e := &atomic.Int64{}
	e.Store(exp)

	m.cache[name] = keyItem{
		key:    cachedKey,
		ID:     id,
		expiry: e,
	}

	return id, nil
}

func (m *KeyManager) GetKey(ctx context.Context, name string, t keyType) ([]byte, int64, error) {
	m.m.RLock()

	exp := time.Now().Add(30 * time.Minute).Unix()

	if key, ok := m.cache[name]; ok {
		key.expiry.Store(exp)

		m.m.RUnlock()
		return key.key, key.ID, nil
	}

	m.m.RUnlock()

	m.m.Lock()
	defer m.m.Unlock()

	if key, ok := m.cache[name]; ok {
		key.expiry.Store(exp)
		return key.key, key.ID, nil
	}

	conn, err := m.pool.Acquire(ctx)

	if err != nil {
		return nil, 0, fmt.Errorf("Failed to acquire database connection")
	}

	defer conn.Release()

	q := queries.New(conn)

	key, err := q.GetKey(ctx, name)

	if err != nil && !errors.Is(err, pgx.ErrNoRows) {
		return nil, 0, fmt.Errorf("Failed to get key from database: %w", err)
	}

	m.keyHMAC.Reset()
	hashNonceSize := m.keyHMAC.Size() + m.keyCipher.BlockSize()
	keyLen := getKeyLength(t)

	// No key in DB
	if err != nil {
		key := make([]byte, hashNonceSize+keyLen)
		cachedKey := make([]byte, keyLen)

		// Fill nonce and key
		rand.Read(key[m.keyHMAC.Size():])

		copy(cachedKey, key[hashNonceSize:])

		// Write nonce and key into hmac
		m.keyHMAC.Write(key[m.keyHMAC.Size():])

		// Write the HMAC sum into the start of the key
		m.keyHMAC.Sum(key[:0])

		enc := cipher.NewCBCEncrypter(m.keyCipher, key[m.keyHMAC.Size():hashNonceSize])

		enc.CryptBlocks(key[hashNonceSize:], key[hashNonceSize:])

		id, err := q.AddKey(ctx, name, key)

		if err != nil {
			return nil, 0, fmt.Errorf("Failed to add key to database: %w", err)
		}

		e := &atomic.Int64{}
		e.Store(exp)

		m.cache[name] = keyItem{
			key:    cachedKey,
			ID:     id,
			expiry: e,
		}

		return cachedKey, id, nil
	}

	keyHMAC := key.KeyCipher[:m.keyHMAC.Size()]
	keyNonce := key.KeyCipher[m.keyHMAC.Size():hashNonceSize]
	keyCipher := key.KeyCipher[hashNonceSize:]

	if len(keyCipher) != keyLen {
		return nil, 0, fmt.Errorf("Key is not of the correct size: Expected %d, got %d", keyLen, len(keyCipher))
	}

	decKey := make([]byte, keyLen)
	dec := cipher.NewCBCDecrypter(m.keyCipher, keyNonce)
	dec.CryptBlocks(decKey, keyCipher)

	m.keyHMAC.Write(keyNonce)
	m.keyHMAC.Write(decKey)

	h := m.keyHMAC.Sum(nil)

	if subtle.ConstantTimeCompare(keyHMAC, h) == 0 {
		return nil, 0, fmt.Errorf("Key hmacs didn't match")
	}

	e := &atomic.Int64{}
	e.Store(exp)

	m.cache[name] = keyItem{
		key:    decKey,
		ID:     key.ID,
		expiry: e,
	}

	return decKey, key.ID, nil
}

func (m *KeyManager) DeleteKey(ctx context.Context, name string) error {
	m.m.Lock()
	defer m.m.Unlock()

	if _, ok := m.cache[name]; ok {
		delete(m.cache, name)
	}

	c, err := m.pool.Acquire(ctx)

	if err != nil {
		return err
	}

	defer c.Release()

	q := queries.New(c)

	rows, err := q.DeleteKey(ctx, name)

	if err != nil {
		return err
	}

	if rows != 1 {
		return fmt.Errorf("No keys with name \"%s\" exist", name)
	}

	return nil
}

func (m *KeyManager) GetSelectingEncrypter(ctx context.Context, name string) (*SelectingEncrypter, error) {
	encKey, _, err := m.GetKey(ctx, name+"_enc_key", Encryption)

	if err != nil {
		return nil, fmt.Errorf("Failed to get encryption key")
	}

	hashKey, _, err := m.GetKey(ctx, name+"_hash_key", HMAC)

	if err != nil {
		return nil, fmt.Errorf("Failed to get HMAC key")
	}

	s, err := NewSelectingEncrypter(encKey, hashKey)

	if err != nil {
		return nil, fmt.Errorf("Failed to create encryptor: %w", err)
	}

	return s, nil
}

// I know, super small function, but it is vitally important
// that the user name generation is consistent because otherwise
// users might not be able to get their encryption keys. This just
// makes sure that user key names are consistent across uses
func (m *KeyManager) getUserKeyName(userId int64) string {
	return fmt.Sprintf("user_%d", userId)
}

func (m *KeyManager) GetUserEncrypter(ctx context.Context, userId int64) (*SelectingEncrypter, error) {
	return m.GetSelectingEncrypter(ctx, m.getUserKeyName(userId))
}

func (m *KeyManager) DeleteUserKeys(ctx context.Context, userId int64) error {
	userKeyName := m.getUserKeyName(userId)

	m.m.Lock()
	defer m.m.Unlock()

	encName := userKeyName + "_enc_key"
	hashName := userKeyName + "_hash_key"

	if _, ok := m.cache[encName]; ok {
		delete(m.cache, encName)
	}

	if _, ok := m.cache[hashName]; ok {
		delete(m.cache, hashName)
	}

	tx, err := m.pool.BeginTx(ctx, pgx.TxOptions{
		IsoLevel:   pgx.RepeatableRead,
		AccessMode: pgx.ReadWrite,
	})

	if err != nil {
		return err
	}

	defer tx.Rollback(context.Background())

	q := queries.New(tx)

	rows, err := q.DeleteKey(ctx, encName)

	if err != nil {
		return fmt.Errorf("Failed to delete user encryption key: %w", err)
	}

	if rows != 1 {
		return fmt.Errorf("No user encryption key exists: %w", err)
	}

	rows, err = q.DeleteKey(ctx, hashName)

	if err != nil {
		return fmt.Errorf("Failed to delete user hash key: %w", err)
	}

	if rows != 1 {
		return fmt.Errorf("No user hash key exists: %w", err)
	}

	return nil
}
