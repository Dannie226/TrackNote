#include "suffix.hpp"
#include <algorithm>
#include <stdexcept>
#include <string_view>

// SA-IS algorithm for computing a suffix array
// Very fun linear time algorithm which I honestly
// mostly don't understand... however, I can adapt
// code to work better with project structure!
//
// Code adapted from the code found here:
// https://github.com/kurpicz/saca-bench/blob/master/sa-is/sais.cpp
// (Kind of just making it more C++-y and
// expanding some macros for type checking,
// plus expanding some function names)
//
// For more information about SA-IS in general,
// there is a very good presentation of how it
// works made by Stanford University, which can
// be found here:
// https://web.stanford.edu/class/archive/cs/cs166/cs166.1196/lectures/04/Small04.pdf

template <typename T>
struct Slice {
    T* data;
    size_t length;

    Slice(std::vector<T>& data) : data(data.data()), length(data.size()) {}
    Slice(const Slice& s) = default;
    Slice(Slice<T> s, size_t start, size_t length) {
        size_t end = start + length;
        if (start > s.length) {
            throw std::out_of_range("Start index is out of range of slice");
        }

        if (end > s.length) {
            throw std::out_of_range("End index is out of range of slice");
        }

        // Gotta deal with overflows...
        // because that gonna be rough
        if (end < start) {
            throw std::out_of_range("End index is out of range of slice");
        }

        this->data = s.data + start;
        this->length = length;
    }
    Slice(std::vector<T>& data, size_t start, size_t length)
        : Slice(Slice(data), start, length) {}

    T& operator[](size_t i) {
        if (i >= length) {
            throw std::out_of_range("Input index is out of range of slice");
        }

        return data[i];
    }

    size_t size() const { return length; }

    T* begin() { return data; }

    T* end() { return data + length; }
};

struct BitSet {
    size_t* data;
    size_t len;

    static constexpr size_t BITS_PER_IND = sizeof(size_t) * 8;

    BitSet(size_t numBits) {
        data = new size_t[numBits / BITS_PER_IND + 1];
        len = numBits;
    }
    BitSet(const BitSet& other) = delete;
    BitSet(BitSet&& other) = delete;

    BitSet& operator=(const BitSet& other) = delete;
    BitSet& operator=(BitSet&& other) = delete;

    ~BitSet() { delete[] data; }

    bool get(size_t i) const {
        if (i >= len) {
            throw std::out_of_range("Input index is out of range of bit set");
        }

        size_t ind = i / BITS_PER_IND;
        size_t off = i % BITS_PER_IND;
        size_t m = 1;
        m <<= off;

        return data[ind] & m ? true : false;
    }

    void set(size_t i, bool val) {
        if (i >= len) {
            throw std::out_of_range("Input index is out of range of bit set");
        }

        size_t ind = i / BITS_PER_IND;
        size_t off = i % BITS_PER_IND;
        size_t m = 1;
        m <<= off;

        size_t p = data[ind];

        data[ind] = val ? m | p : (~m) & p;
    }
};

typedef unsigned char uchar;

const size_t EMPTY = -1;

// Reads out a value from the buffer
// Can either read out a single byte (this i
// for computing the initial suffix array),
// or it can read out a size_t which is
// used for the recursive step when re-evaluating
// the names
static size_t charGet(size_t size, const void* s, size_t i) {
    return size == sizeof(size_t) ? ((const size_t*)s)[i]
                                  : ((const uchar*)s)[i];
}

// Checks if a byte is a left-most S-type
// This uses the type array to do this
static bool isLMS(const BitSet& t, size_t i) {
    if (i == 0) {
        return false;
    }

    return t.get(i) && !t.get(i - 1);
}

// Fills buckets for the induced sorting step
// End is a boolean for whether or not the values
// in the bucket should point to the end of the
// bucket or the start of it.
static void fillBuckets(const void* str, size_t stringLen,
                        std::vector<size_t>& buckets, size_t max,
                        size_t itemSize, bool end) {
    // Clear all the buckets
    buckets.clear();
    buckets.resize(max, 0);

    // Get value counts
    for (size_t i = 0; i < stringLen; i++) {
        buckets[charGet(itemSize, str, i)]++;
    }

    size_t sum = 0;
    for (size_t i = 0; i < max; i++) {
        sum += buckets[i];
        if (end) {
            buckets[i] = sum - 1; // put end of bucket
        } else {
            buckets[i] = sum - buckets[i]; // put start of bucket
        }
    }
}

// Runs an induced sort step on the L-type values
// in the string
static void induceLargeSuffixArray(const BitSet& t, Slice<size_t> suffixArray,
                                   const void* str,
                                   std::vector<size_t>& buckets, size_t max,
                                   size_t itemSize, size_t level) {
    fillBuckets(str, suffixArray.size(), buckets, max, itemSize, false);

    if (level == 0) {
        buckets[0]++;
    }

    for (size_t i = 0; i < suffixArray.size(); i++) {
        size_t j = suffixArray[i];

        if (j == 0 || j == EMPTY) {
            continue;
        }

        j--;

        if (t.get(j)) {
            continue;
        }

        suffixArray[buckets[charGet(itemSize, str, j)]++] = j;
    }
}

// Runs an induced sort step on the S-type values
// in the string
static void induceSmallSuffixArray(const BitSet& t, Slice<size_t> suffixArray,
                                   const void* str,
                                   std::vector<size_t>& buckets, size_t max,
                                   size_t itemSize, size_t level) {
    fillBuckets(str, suffixArray.size(), buckets, max, itemSize, true);

    for (size_t i = suffixArray.size(); i > 0; i--) {
        size_t j = suffixArray[i - 1];

        if (j == 0 || j == EMPTY) {
            continue;
        }

        j--;

        if (!t.get(j)) {
            continue;
        }

        suffixArray[buckets[charGet(itemSize, str, j)]--] = j;
    }
}

// Runs the SA-IS algorithm on the given string
// s is assumed to have a terminator in the string
// itself
// s and suffixArray must have the same length
static void SAIS(const void* s, Slice<size_t> suffixArray, size_t max,
                 size_t itemSize, size_t level) {
    size_t n = suffixArray.size();

    if (n == 0) {
        return;
    }

    if (n == 1) {
        suffixArray[0] = 0;
        return;
    }

    BitSet t(n);

    t.set(n - 2, false);
    t.set(n - 1, true);

    // Fill the type bitset
    // true is Smaller type, false is larger type
    for (size_t i = n - 2; i > 0; i--) {
        size_t c = charGet(itemSize, s, i - 1);
        size_t n = charGet(itemSize, s, i);

        t.set(i - 1, (c < n) || (c == n && t.get(i)));
    }

    std::vector<size_t> buckets;

    fillBuckets(s, n, buckets, max, itemSize, true);

    for (size_t i = 0; i < n; i++) {
        suffixArray[i] = EMPTY;
    }

    for (size_t i = n - 1; i > 0; i--) {
        if (isLMS(t, i - 1)) {
            suffixArray[buckets[charGet(itemSize, s, i - 1)]--] = i - 1;
        }
    }

    suffixArray[0] = n - 1;

    induceLargeSuffixArray(t, suffixArray, s, buckets, max, itemSize, level);
    induceSmallSuffixArray(t, suffixArray, s, buckets, max, itemSize, level);

    size_t n1 = 0;

    for (size_t i = 0; i < n; i++) {
        if (isLMS(t, suffixArray[i])) {
            suffixArray[n1++] = suffixArray[i];
        }
    }

    for (size_t i = n1; i < n; i++) {
        suffixArray[i] = EMPTY;
    }

    size_t name = 0, prev = -1;

    for (size_t i = 0; i < n1; i++) {
        size_t pos = suffixArray[i];
        bool diff = false;

        for (size_t d = 0; d < n; d++) {
            if (prev == -1 || pos + d == n - 1 || prev + d == n - 1 ||
                charGet(itemSize, s, pos + d) !=
                    charGet(itemSize, s, prev + d) ||
                t.get(pos + d) != t.get(prev + d)) {
                diff = true;
                break;
            } else if (d > 0 && (isLMS(t, pos + d) || isLMS(t, prev + d))) {
                break;
            }
        }

        if (diff) {
            name++;
            prev = pos;
        }

        pos /= 2;

        suffixArray[n1 + pos] = name - 1;
    }

    for (size_t i = n, j = n - 1; i > n1; i--) {
        if (suffixArray[i - 1] != EMPTY) {
            suffixArray[j--] = suffixArray[i - 1];
        }
    }

    Slice<size_t> sufArr1(suffixArray, 0, n1), s1(suffixArray, n - n1, n1);

    if (name < n1) {
        SAIS(s1.data, sufArr1, name, sizeof(size_t), level + 1);
    } else {
        for (size_t i = 0; i < n1; i++) {
            sufArr1[s1[i]] = i;
        }
    }

    fillBuckets(s, n, buckets, max, itemSize, true);

    for (size_t i = 1, j = 0; i < n; i++) {
        if (isLMS(t, i)) {
            s1[j++] = i;
        }
    }

    for (size_t i = 0; i < n1; i++) {
        suffixArray[i] = s1[suffixArray[i]];
    }

    for (size_t i = n1; i < n; i++) {
        suffixArray[i] = EMPTY;
    }

    for (size_t i = n1; i > 0; i--) {
        size_t j = suffixArray[i - 1];
        suffixArray[i - 1] = EMPTY;
        if (level == 0 && i == 1) {
            suffixArray[0] = n - 1;
        } else {
            suffixArray[buckets[charGet(itemSize, s, j)]--] = j;
        }
    }

    induceLargeSuffixArray(t, suffixArray, s, buckets, max, itemSize, level);
    induceSmallSuffixArray(t, suffixArray, s, buckets, max, itemSize, level);
}

void ComputeSuffixArray(const std::string& s,
                        std::vector<size_t>& suffixArray) {
    suffixArray.clear();
    suffixArray.resize(s.size() + 1);

    // Get suffix array
    SAIS(s.data(), suffixArray, 256, sizeof(char), 0);
}

void FindSubstring(const std::string& search, const std::string& str,
                   const std::vector<size_t>& suffixArray,
                   std::vector<size_t>& indices) {
    auto l = std::lower_bound(suffixArray.begin(), suffixArray.end(), search,

                              [str](size_t i, const std::string& search) {
                                  std::string_view v(str);
                                  v = v.substr(i, search.size());
                                  return v < search;
                              });

    auto u = std::upper_bound(suffixArray.begin(), suffixArray.end(), search,

                              [str](const std::string& search, size_t i) {
                                  std::string_view v(str);
                                  v = v.substr(i, search.size());
                                  return search < v;
                              });

    size_t len = u - l;

    indices.clear();
    indices.reserve(len);

    for (; l != u; l++) {
        indices.push_back(*l);
    }

    std::sort(indices.begin(), indices.end(),
              [](size_t a, size_t b) { return a < b; });
}
