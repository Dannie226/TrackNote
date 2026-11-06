package middleware

import (
	"context"
	"log/slog"
	"net/http"

	"github.com/jackc/pgx/v5"
	"github.com/jackc/pgx/v5/pgxpool"
)

func SqlMiddleware(pool *pgxpool.Pool) Middleware {
	logger := slog.Default().WithGroup("Sql Middleware")

	return func(h http.Handler) http.Handler {
		return http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
			i := new(sqlInfo)
			i.pool = pool

			var mode pgx.TxAccessMode

			if r.Method == "GET" || r.Method == "QUERY" {
				mode = pgx.ReadOnly
				i.readonly = true
			} else {
				mode = pgx.ReadWrite
				i.readonly = false
			}

			tx, err := pool.BeginTx(r.Context(), pgx.TxOptions{
				IsoLevel:   pgx.RepeatableRead,
				AccessMode: mode,
			})

			if err != nil {
				logger.Error("Failed to get transaction from pool", "error", err)

				w.WriteHeader(http.StatusInternalServerError)
				return
			}

			i.tx = tx

			// Rollback the transaction if something goes wrong
			// Helpful so that way I don't have to remember to do it
			// I still have to remember to commit the transaction, but
			// not to roll it back
			defer tx.Rollback(context.Background())

			r2 := r.WithContext(addSqlInfo(r.Context(), i))

			h.ServeHTTP(w, r2)
		})
	}
}
