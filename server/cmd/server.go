package main

import (
	"net/http"

	"github.com/Dannie226/TrackNote/server/internal/middleware"
	"github.com/jackc/pgx/v5/pgxpool"
)

func getServeMux(pool *pgxpool.Pool) http.Handler {
	mux := http.NewServeMux()

	return middleware.StackMiddleware(
		mux,
		middleware.LoggingMiddleware,
		middleware.SqlMiddleware(pool),
		middleware.AuthMiddleware(map[string]bool{}),
	)
}
