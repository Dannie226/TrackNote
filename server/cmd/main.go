package main

import (
	"context"
	"crypto/tls"
	"log"
	"log/slog"
	"net/http"
	"os"
	"time"

	"github.com/Dannie226/TrackNote/server/internal/keys"
	"github.com/aws/aws-sdk-go-v2/aws"
	"github.com/aws/aws-sdk-go-v2/config"
	"github.com/aws/aws-sdk-go-v2/credentials/ec2rolecreds"
	"github.com/jackc/pgx/v5/pgxpool"
)

func main() {
	cfg, err := LoadConfig("../.secrets/config.json")

	if err != nil {
		log.Fatal(err)
	}

	awsCfg, err := config.LoadDefaultConfig(
		context.Background(),
		config.WithCredentialsProvider(aws.NewCredentialsCache(ec2rolecreds.New())),
	)

	if err != nil {
		log.Fatal(err)
	}

	pool, err := pgxpool.New(context.Background(), cfg.DBUrl)

	if err != nil {
		log.Fatal(err)
	}

	// Testing KEK just so I have something...
	kek := LoadKEK(awsCfg)

	keyManager, err := keys.NewKeyManager(pool, kek[:])

	if err != nil {
		log.Fatal(err)
	}

	slog.SetDefault(slog.New(slog.NewJSONHandler(os.Stdout, &slog.HandlerOptions{
		AddSource: true,
	})))

	handler, err := getServeMux(pool, cfg, awsCfg, keyManager)

	if err != nil {
		log.Fatal(err)
	}

	cert, err := tls.LoadX509KeyPair("./server.crt", "./server.key")

	if err != nil {
		log.Fatal(err)
	}

	go (func() {
		redirectToHTTPS := func(w http.ResponseWriter, req *http.Request) {
			http.Redirect(w, req, "https://localhost:8443/"+req.RequestURI, http.StatusMovedPermanently)
		}
		srv := &http.Server{
			Handler:      http.HandlerFunc(redirectToHTTPS),
			ReadTimeout:  60 * time.Second,
			WriteTimeout: 60 * time.Second,
			Addr:         ":8080",
		}

		log.Fatal(srv.ListenAndServe())
	})()

	go (func() {
		srvCfg := &tls.Config{
			MinVersion: tls.VersionTLS13,
			CurvePreferences: []tls.CurveID{
				tls.X25519MLKEM768, // Go 1.24+
				tls.X25519,         // Go 1.8+
				tls.CurveP256,
				tls.CurveP384,
			},
			Certificates: []tls.Certificate{
				cert,
			},
			NextProtos: []string{"h2", "http/1.1"},
		}

		srvList, err := tls.Listen("tcp", ":8443", srvCfg)

		if err != nil {
			log.Fatal(err)
		}

		protocols := &http.Protocols{}

		protocols.SetUnencryptedHTTP2(true)
		protocols.SetHTTP1(true)

		srv := &http.Server{
			Addr:      ":8443",
			Handler:   handler,
			Protocols: protocols,

			MaxHeaderBytes: 1024,
			IdleTimeout:    1 * time.Minute,
			// Consider setting ReadTimeout, WriteTimeout, and IdleTimeout
			// to prevent connections from taking resources indefinitely.
		}

		log.Fatal(srv.Serve(srvList))
	})()
}
