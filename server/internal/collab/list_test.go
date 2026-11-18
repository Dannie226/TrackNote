package collab_test

import (
	"maps"
	"runtime"
	"sync"
	"testing"

	"github.com/Dannie226/TrackNote/server/internal/collab"
	"github.com/stretchr/testify/require"
)

func TestList(t *testing.T) {
	require := require.New(t)

	l := collab.NewConcurrentList[int]()

	require.Equal(0, l.Insert(1), "List insert didn't return correct index: Insertion: %d", 1)
	require.Equal(1, l.Insert(2), "List insert didn't return correct index: Insertion: %d", 2)
	require.Equal(2, l.Insert(3), "List insert didn't return correct index: Insertion: %d", 3)

	for i, v := range l.All() {
		require.Equal(i+1, v, "List didn't store values in list")
	}

	require.Equal(3, l.Len(), "List didn't have the correct number of elements")

	l.Clear()
	require.Equal(0, l.Len(), "Clearing list didn't reset length to zero")

	for range l.All() {
		require.Fail("List should not have any iteration after clear")
	}
}

func TestListLarge(t *testing.T) {
	require := require.New(t)

	l := collab.NewConcurrentList[int]()

	for i := range 128 {
		require.Equal(i, l.Insert(i+1), "List didn't return correct index: Insertion: %d", i)
	}

	for i, v := range l.All() {
		require.Equal(i+1, v, "List didn't store values in list: index: %d, value: %d", i, v)
	}

	require.Equal(128, l.Len(), "List didn't have the correct number of elements")

	l.Clear()
	require.Equal(0, l.Len(), "Clearing list didn't reset length to zero")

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

	indices := make([]map[listElem]int, int(parallelism))

	wait := make(chan any)
	for i := range parallelism {
		indices[i] = make(map[listElem]int)
		wg.Go(func() {
			// Make sure all goroutines start at the same time
			<-wait
			for j := range iterations {
				e := listElem{i, j}
				indices[i][e] = l.Insert(e)
			}
		})
	}

	close(wait)

	wg.Wait()

	combInd := make(map[listElem]int)

	for _, m := range indices {
		maps.Copy(combInd, m)
	}

	m := make(map[listElem]bool)

	for i, e := range l.All() {
		require.Equal(i, combInd[e], "Inserted index doesn't match iteration index: Element: %v", e)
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
	require.Equal(int(iterations*parallelism), l.Len(), "List didn't have the correct number of elements")

	l.Clear()
	require.Equal(0, l.Len(), "Clearing list didn't reset length to zero")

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

	indices := make([]map[listElem]int, int(parallelism))

	wait := make(chan any)
	for i := range parallelism {
		indices[i] = make(map[listElem]int)
		wg.Go(func() {
			// Make sure all goroutines start at the same time
			<-wait
			for j := range iterations {
				e := listElem{i, j}
				indices[i][e] = l.Insert(e)
			}
		})
	}

	close(wait)

	wg.Wait()

	combInd := make(map[listElem]int)

	for _, m := range indices {
		maps.Copy(combInd, m)
	}

	m := make(map[listElem]bool)

	for i, e := range l.All() {
		require.Equal(i, combInd[e], "Inserted index doesn't match iteration index: Element: %v", e)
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
	require.Equal(int(iterations*parallelism), l.Len(), "List didn't have the correct number of elements")

	l.Clear()
	require.Equal(0, l.Len(), "Clearing list didn't reset length to zero")

	for range l.All() {
		require.Fail("List should have no items after clearing")
	}
}
