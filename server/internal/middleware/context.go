package middleware

import (
	"context"
	"log/slog"

	"github.com/Dannie226/TrackNote/server/internal/queries"
	"github.com/jackc/pgx/v5"
	"github.com/jackc/pgx/v5/pgxpool"
)

type contextKey int

var logKey contextKey = 0
var sqlKey contextKey = 1
var idKey contextKey = 2

type sqlInfo struct {
	pool     *pgxpool.Pool
	tx       pgx.Tx
	readonly bool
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

func addUserID(ctx context.Context, userID int64) context.Context {
	return context.WithValue(ctx, idKey, userID)
}

func GetUserID(ctx context.Context) int64 {
	return ctx.Value(idKey).(int64)
}
