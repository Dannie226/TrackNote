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

type SqlInfo struct {
	Pool     *pgxpool.Pool
	Tx       pgx.Tx
	Readonly bool
}

type AuthInfo struct {
	UserId         int64
	UserSelector   *keys.SelectingEncrypter
	GlobalSelector *keys.SelectingEncrypter
	Manager        *keys.KeyManager
}

func AddLogger(ctx context.Context, logger *slog.Logger) context.Context {
	return context.WithValue(ctx, logKey, logger)
}

func GetLogger(ctx context.Context) *slog.Logger {
	return ctx.Value(logKey).(*slog.Logger)
}

func AddSQLInfo(ctx context.Context, info *SqlInfo) context.Context {
	return context.WithValue(ctx, sqlKey, info)
}

func GetQueries(ctx context.Context) (*queries.Queries, pgx.Tx) {
	tx := ctx.Value(sqlKey).(*SqlInfo).Tx

	return queries.New(tx), tx
}

func IsReadonly(ctx context.Context) bool {
	return ctx.Value(sqlKey).(*SqlInfo).Readonly
}

func GetPool(ctx context.Context) *pgxpool.Pool {
	return ctx.Value(sqlKey).(*SqlInfo).Pool
}

func AddKeyManager(ctx context.Context, manager *keys.KeyManager) context.Context {
	return context.WithValue(ctx, managerKey, manager)
}

func GetKeyManager(ctx context.Context) *keys.KeyManager {
	return ctx.Value(managerKey).(*keys.KeyManager)
}

func AddAuthInfo(ctx context.Context, authInfo *AuthInfo) context.Context {
	return context.WithValue(ctx, authKey, authInfo)
}

func GetUserID(ctx context.Context) int64 {
	return ctx.Value(authKey).(*AuthInfo).UserId
}

func GetUserSelector(ctx context.Context) *keys.SelectingEncrypter {
	return ctx.Value(authKey).(*AuthInfo).UserSelector
}

func GetGlobalSelector(ctx context.Context) *keys.SelectingEncrypter {
	return ctx.Value(authKey).(*AuthInfo).GlobalSelector
}
