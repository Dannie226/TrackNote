package middleware

import (
	"context"
	"log/slog"

	"github.com/Dannie226/TrackNote/server/internal/keys"
	"github.com/Dannie226/TrackNote/server/internal/queries"
	"github.com/jackc/pgx/v5"
	"github.com/jackc/pgx/v5/pgxpool"
)

type contextKey int

var logKey contextKey = 0
var sqlKey contextKey = 1
var managerKey contextKey = 2
var authKey contextKey = 3

type sqlInfo struct {
	pool     *pgxpool.Pool
	tx       pgx.Tx
	readonly bool
}

type authInfo struct {
	userId         int64
	userSelector   *keys.SelectingEncrypter
	globalSelector *keys.SelectingEncrypter
	manager        *keys.KeyManager
}

func addLogger(ctx context.Context, logger *slog.Logger) context.Context {
	return context.WithValue(ctx, logKey, logger)
}

func GetLogger(ctx context.Context) *slog.Logger {
	return ctx.Value(logKey).(*slog.Logger)
}

func addSqlInfo(ctx context.Context, info *sqlInfo) context.Context {
	return context.WithValue(ctx, sqlKey, info)
}

func GetQueries(ctx context.Context) (*queries.Queries, pgx.Tx) {
	tx := ctx.Value(sqlKey).(*sqlInfo).tx

	return queries.New(tx), tx
}

func IsReadonly(ctx context.Context) bool {
	return ctx.Value(sqlKey).(*sqlInfo).readonly
}

func GetPool(ctx context.Context) *pgxpool.Pool {
	return ctx.Value(sqlKey).(*sqlInfo).pool
}

func addKeyManager(ctx context.Context, manager *keys.KeyManager) context.Context {
	return context.WithValue(ctx, managerKey, manager)
}

func GetKeyManager(ctx context.Context) *keys.KeyManager {
	return ctx.Value(managerKey).(*keys.KeyManager)
}

func addAuthInfo(ctx context.Context, authInfo *authInfo) context.Context {
	return context.WithValue(ctx, authKey, authInfo)
}

func GetUserID(ctx context.Context) int64 {
	return ctx.Value(authKey).(*authInfo).userId
}

func GetUserSelector(ctx context.Context) *keys.SelectingEncrypter {
	return ctx.Value(authKey).(*authInfo).userSelector
}

func GetGlobalSelector(ctx context.Context) *keys.SelectingEncrypter {
	return ctx.Value(authKey).(*authInfo).globalSelector
}
