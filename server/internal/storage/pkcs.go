package storage

import (
	"errors"
	"slices"
)

// Returns the padded length of a buffer of size l
// when padded using PKCS#7 to 16 bytes
func PKCSPadLength(l int) int {
	padNum := 16 - (l % 16)
	return l + padNum
}

// Appends src padded to 16 bytes using PKCS#7 to
// dst and returns the result
func PKCSAppend(dst []byte, src []byte) []byte {
	padNum := 16 - (len(src) % 16)
	l := len(src) + padNum

	dst = slices.Grow(dst, l)

	dst = append(dst, src...)

	for i := len(src); i < l; i++ {
		dst = append(dst, byte(padNum))
	}

	return dst
}

// Removes PKCS#7 padding from src
// If the padding is not PKCS#7 padding, then
// the function returns an error
func PKCSUnpad(src []byte) ([]byte, error) {
	if len(src) < 16 {
		return src, errors.New("Slice is not PKCS#7 Padded to 16 bytes")
	}

	last := int(src[len(src)-1])

	if last > 16 || last < 1 {
		return src, errors.New("Slice is not PKCS#7 Padded to 16 bytes")
	}

	return src[:len(src)-last], nil
}
