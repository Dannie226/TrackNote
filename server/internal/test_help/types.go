package testhelp

type Any[T any] struct{}

func (_ Any[T]) Match(v any) bool {
	_, ok := v.(T)

	return ok
}
