package main

import (
	"fmt"
	"regexp"
	"log"
	
	"github.com/alexedwards/argon2id"
)

// user@domain.tld
var email_regex = regexp.MustCompile(`^[A-Za-z0-9._%+\-]+@[A-Za-z0-9\-]+(\.[A-Za-z0-9\-]+)*\.[A-Za-z]{2,}$`)

func ValidEmail(s string) bool {
	return len(s) <= 254 && email_regex.MatchString(s)
}

func ValidPassword(s string) bool {
	if len(s) < 15 || len(s) > 64 {
		return false
	}
	for i := 0; i < len(s); i++ {
		if s[i] < 32 || s[i] > 126 {
			return false
		}
	}
	return true
}

func main() {
	emails := []string{"user@example.com", "bad@", "a@b", "x.y+z@sub.domain.org", "no at.com"}
	for _, e := range emails {
		fmt.Printf("%-25q valid=%v\n", e, ValidEmail(e))
	}

	passwords := []string{
		"short",
		"exactly15chars!",
		"has a space and symbols !@#$%^&*()",
		"tab\tcharacter-not-allowed",
		"café-with-non-ascii-chars",
	}
	hashes := make([]string, len(passwords))

	for i := 0; i < len(passwords); i++ {
		var err error
		hashes[i], err = argon2id.CreateHash(
			passwords[i],
			argon2id.DefaultParams,
		)
		if err != nil {
			log.Fatal(err)
		}

		fmt.Printf("%-40q valid=%v\n",
		passwords[i], ValidPassword(passwords[i]))
		fmt.Printf("\n")
		fmt.Printf(hashes[i])
		fmt.Printf("\n")
	}

	for i := 0; i < len(passwords); i++ {
		match, err := argon2id.ComparePasswordAndHash(
			passwords[i], hashes[i],
		)
		if err != nil {
			log.Fatal(err)
		}
		log.Printf("Match: %v", match)
	}
}
