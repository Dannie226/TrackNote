package collab_test

import (
	"runtime"
	"sync"
	"testing"

	"github.com/Dannie226/TrackNote/server/internal/collab"
	"github.com/stretchr/testify/require"
)

func TestList(t *testing.T) {
	require := require.New(t)

	l := collab.NewConcurrentList[int]()

	l.Insert(1)
	l.Insert(2)
	l.Insert(3)

	for i, v := range l.All() {
		require.Equal(i+1, v, "List didn't store values in list")
	}

	l.Clear()

	for range l.All() {
		require.Fail("List should not have any iteration after clear")
	}
}

func TestListLarge(t *testing.T) {
	require := require.New(t)

	l := collab.NewConcurrentList[int]()

	for i := range 128 {
		l.Insert(i + 1)
	}

	for i, v := range l.All() {
		require.Equal(i+1, v, "List didn't store values in list: index: %d, value: %d", i, v)
	}

	l.Clear()

	for range l.All() {
		require.Fail("List should not have any iteration after clear")
	}
}

func TestListConcurrent(t *testing.T) {
	type listElem struct {
		ThreadID uint64
		IterID   uint64
	}

	require := require.New(t)

	l := collab.NewConcurrentList[listElem]()

	wg := sync.WaitGroup{}

	parallelism := uint64(4)
	iterations := uint64(4)

	wait := make(chan any)
	for i := range parallelism {
		wg.Go(func() {
			// Make sure all goroutines start at the same time
			<-wait
			for j := range iterations {
				e := listElem{i, j}
				l.Insert(e)
			}
		})
	}

	// start goroutines
	close(wait)

	wg.Wait()

	m := make(map[listElem]bool)

	// Unfortunately because I am testing concurrency, I cannot
	// guarantee an ordering of the elements, so I have to do
	// something like this where I just check if the list has all
	// the elements
	for _, e := range l.All() {
		m[e] = true
	}

	for i := range parallelism {
		for j := range iterations {
			e := listElem{i, j}
			require.True(m[e], "List was not added to: Thread ID: %d, Iteration: %d", i, j)
			delete(m, e)
		}
	}

	require.Equal(0, len(m), "Should only have the inserted values")

	l.Clear()

	for range l.All() {
		require.Fail("List should have no items after clearing")
	}
}

func TestListLargeConcurrent(t *testing.T) {
	type listElem struct {
		ThreadID uint64
		IterID   uint64
	}

	require := require.New(t)

	l := collab.NewConcurrentList[listElem]()

	wg := sync.WaitGroup{}

	parallelism := uint64(runtime.GOMAXPROCS(0))

	if parallelism < 8 {
		parallelism = 8
	}

	iterations := 65536 / parallelism

	wait := make(chan any)
	for i := range parallelism {
		wg.Go(func() {
			// Make sure all goroutines start at the same time
			<-wait
			for j := range iterations {
				e := listElem{i, j}
				l.Insert(e)
			}
		})
	}

	close(wait)

	wg.Wait()

	m := make(map[listElem]bool)

	for _, e := range l.All() {
		m[e] = true
	}

	for i := range parallelism {
		for j := range iterations {
			e := listElem{i, j}
			require.True(m[e], "List was not added to: Thread ID: %d, Iteration: %d", i, j)
			delete(m, e)
		}
	}

	require.Equal(0, len(m), "Should only have the inserted values")

	l.Clear()

	for range l.All() {
		require.Fail("List should have no items after clearing")
	}
}
