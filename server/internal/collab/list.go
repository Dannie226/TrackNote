package collab

import (
	"iter"
	"sync"
	"sync/atomic"
)

const slotCount = 64

type node[T any] struct {
	updates   [slotCount]T
	head      atomic.Uint64
	next      atomic.Pointer[node[T]]
	nodeIndex uint64
}

type ConcurrentList[T any] struct {
	head  atomic.Pointer[node[T]]
	tail  atomic.Pointer[node[T]]
	nodes sync.Pool
}

func NewConcurrentList[T any]() *ConcurrentList[T] {
	n := &node[T]{}

	l := &ConcurrentList[T]{
		nodes: sync.Pool{
			New: func() any {
				return &node[T]{}
			},
		},
	}

	l.head.Store(n)
	l.tail.Store(n)

	return l
}

// Function for concurrently inserting
// into a list. Returns the index that the
// value was inserted in. Safe to be called
// concurrently with All (and Insert). Not
// safe to be called concurrently with Clear.
func (l *ConcurrentList[T]) Insert(val T) int {
	var slot *node[T]
	var index int

	for {
		t := l.tail.Load()
		i := t.head.Load()

		if i == slotCount {
			n := l.nodes.Get().(*node[T])
			n.head.Store(1)
			n.nodeIndex = t.nodeIndex + 1

			if l.tail.CompareAndSwap(t, n) {
				t.next.Store(n)
				slot = n
				index = 0
				break
			}

			n.nodeIndex = 0
			n.head.Store(0)
			l.nodes.Put(n)
		} else {
			if t.head.CompareAndSwap(i, i+1) {
				slot = t
				index = int(i)
				break
			}
		}
	}

	slot.updates[index] = val

	return int(slot.nodeIndex*slotCount) + index
}

// Function for getting the length of the list.
// Safe to be called concurrently with Insert and
// All, although you might not get exactly the same
// results from these without other synchronization
// in place
func (l *ConcurrentList[T]) Len() int {
	t := l.tail.Load()

	return int(t.nodeIndex*slotCount + t.head.Load())
}

// Function for iterating over everything in
// a list.  Safe to be called concurrently with
// Insert (and All). Not safe to be called
// concurrently with Clear.
func (l *ConcurrentList[T]) All() iter.Seq2[int, T] {
	return func(yield func(i int, val T) bool) {
		t := l.head.Load()
		i := 0

		for t != nil {
			h := 0
			for {
				end := t.head.Load()

				if h >= int(end) {
					break
				}

				if !yield(i, t.updates[h]) {
					return
				}

				h++
				i++
			}

			t = t.next.Load()
		}
	}
}

// Function for clearing a list
// Not safe to be called concurrently with
// any other method (including Clear itself)
func (l *ConcurrentList[T]) Clear() {
	h := l.head.Load()

	for h != nil {
		h.head.Store(0)
		h.nodeIndex = 0
		clear(h.updates[:])

		l.nodes.Put(h)
		h = h.next.Swap(nil)
	}

	n := l.nodes.Get().(*node[T])
	l.head.Store(n)
	l.tail.Store(n)
}
