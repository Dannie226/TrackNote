package main

import (
	"encoding/json/v2"
	"fmt"
	"os"
)

type Config struct {
	DBUrl        string `json:"db_url"`
	ClientID     string `json:"client_id"`
	ClientSecret string `json:"client_secret"`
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
