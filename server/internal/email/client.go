package email

import (
	"bytes"
	"crypto/tls"
	"fmt"
	"net"
	"time"

	"github.com/emersion/go-sasl"
	"github.com/emersion/go-smtp"
)

type EmailConfig struct {
	Host    string `json:"host"`
	Emailer string `json:"emailer"`

	Identity string `json:"identity"`
	Username string `json:"username"`
	Password string `json:"password"`
}

type EmailClient struct {
	cfg   EmailConfig
	creds sasl.Client
}

func NewClient(cfg EmailConfig) *EmailClient {
	creds := sasl.NewPlainClient(cfg.Identity, cfg.Username, cfg.Password)

	return &EmailClient{
		creds: creds,
		cfg:   cfg,
	}
}

func (c *EmailClient) SendEmail(message string, to string) error {
	if c == nil {
		return nil
	}

	dialer := net.Dialer{
		Timeout: 20 * time.Second,
	}

	nConn, err := dialer.Dial("tcp", c.cfg.Host)

	if err != nil {
		return fmt.Errorf("Failed to dial SMTP server: %w", err)
	}

	host, _, err := net.SplitHostPort(c.cfg.Host)

	if err != nil {
		return fmt.Errorf("Failed to split host and port: %w", err)
	}

	nConn.SetDeadline(time.Now().Add(20 * time.Second))

	conn, err := smtp.NewClientStartTLS(nConn, &tls.Config{
		ServerName: host,
	})

	if err != nil {
		return fmt.Errorf("Failed to connect to SMTP server: %w", err)
	}

	defer (func() {
		err := conn.Quit()

		if err != nil {
			conn.Close()
		}
	})()

	conn.CommandTimeout = 20 * time.Second
	conn.SubmissionTimeout = 20 * time.Second

	err = conn.Auth(c.creds)

	if err != nil {
		return fmt.Errorf("Failed to authenticate with SMTP server: %w", err)
	}

	buf := bytes.NewBuffer(nil)

	err = conn.Mail(c.cfg.Emailer, nil)

	if err != nil {
		return fmt.Errorf("Failed to start email: %w", err)
	}

	err = conn.Rcpt(to, nil)

	if err != nil {
		return fmt.Errorf("Failed to add email recipient: %w", err)
	}

	fmt.Fprintf(buf, "From: %s\n", c.cfg.Emailer)
	fmt.Fprintf(buf, "To: %s\n", to)

	fmt.Fprintf(buf, "Subject: Verify Your Email!\n\n")

	buf.WriteString(message)

	w, err := conn.Data()

	if err != nil {
		return fmt.Errorf("Failed to get data writer: %w", err)
	}

	_, err = buf.WriteTo(w)

	if err != nil {
		return fmt.Errorf("Failed to write email: %w", err)
	}

	err = w.Close()

	if err != nil {
		return fmt.Errorf("Failed to close email writer: %w", err)
	}

	return nil
}
