package main

import (
	"encoding/json/v2"
	"fmt"
	"os"

	"github.com/Dannie226/TrackNote/server/internal/email"
)

type Config struct {
	DBUrl        string `json:"db_url"`
	ClientID     string `json:"client_id"`
	ClientSecret string `json:"client_secret"`

	Email email.EmailConfig `json:"email"`
}

func LoadConfig(filename string) (*Config, error) {
	data, err := os.ReadFile(filename)

	if err != nil {
		return nil, fmt.Errorf("Failed to read config file")
	}

	c := &Config{}

	if err := json.Unmarshal(data, c); err != nil {
		return nil, fmt.Errorf("Failed to unmarshal configuration: %w", err)
	}

	return c, nil
}
