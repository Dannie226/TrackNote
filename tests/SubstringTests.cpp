#include "./Check.hpp"
#include <algorithm>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

#include <docs/suffix.hpp>

std::string simple_str = "the dog was in the hole";
std::string pangram_str = "the quick brown fox jumped over the lazy dog";
std::string rep_str = "aaaabbbbccccddddeeeeffff";
std::string story_str =
    "The city was quiet in the early hours of the morning, although it was "
    "never entirely silent. Somewhere beyond the old stone walls, a machine "
    "hummed continuously, producing a sound so consistent that the people who "
    "lived nearby had long since forgotten that it existed. The machine had "
    "been there before the construction of the railway, before the "
    "reconstruction of the northern bridge, and perhaps even before the "
    "establishment of the city itself. Nobody knew exactly when the machine "
    "had been built, nobody knew exactly what the machine was supposed to "
    "accomplish, and nobody knew exactly why the machine continued to operate.";

std::string fun_seq_str = R"#(aaaaaaaaabaaaaaaaaacaaaaaaaaadaaaaaaaaaeaaaaaaaaaf
baaaaaaaaabaaaaaaaaabaaaaaaaaacaaaaaaaaabaaaaaaaaa
abcdeabcdfabcdgabcdhabcdiabcdjabcdeabcdfabcdg
xyzxyzxyzyzxyzxyzxyxyzxyzxyzxyzxyzyzxyz
01010101010101010101010101010101010101010101010101
00000000000000000000000000000000000000000000000001
10000000000000000000000000000000000000000000000000
01234567890123456789012345678901234567890123456789
12345123451234512346123451234512347123451234512345
ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz
abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ
thequickbrownfoxjumpsoverthelazydog
thequickbrownfoxjumpsoverthequickbrowndog
thequickbrownfoxjumpsoverthelazyfox
thequickbrownfoxjumpsoverthelazydogthequickbrownfox)#";

#define CHECK_RET_BEG                                                          \
    {                                                                          \
        int __prev_test_failures_dont_overwrite_name_pls = checkFailures

#define CHECK_RET_END                                                          \
    if (__prev_test_failures_dont_overwrite_name_pls < checkFailures)          \
        return;                                                                \
    }

template <typename F>
void TestSubstring(const std::string& str, F testFunc) {
    // SA-IS test vector
    std::vector<size_t> sais;

    // Reference vector
    std::vector<size_t> ref;

    sais.clear();
    ref.clear();

    sais.reserve(str.size() + 1);
    ref.reserve(str.size() + 1);

    for (size_t i = 0; i <= str.size(); i++) {
        ref.push_back(i);
    }

    std::sort(ref.begin(), ref.end(), [&str](size_t a, size_t b) {
        std::string_view av = str;
        av = av.substr(a);

        std::string_view bv = str;
        bv = bv.substr(b);

        return av < bv;
    });

    ComputeSuffixArray(str, sais);

    CHECK_RET_BEG;
    CHECK(sais.size() == ref.size());
    CHECK_RET_END;

    CHECK_RET_BEG;
    for (size_t i = 0; i < sais.size(); i++) {
        CHECK(sais[i] == ref[i]);
    }
    CHECK_RET_END;

    testFunc(str, sais);
}

void TestSubstringMatches(const std::string& str, const std::string& search,
                          const std::vector<size_t>& sa,
                          size_t expectedMatches = -1) {
    std::vector<size_t> matches;
    std::vector<size_t> ref;

    FindSubstring(search, str, sa, matches);

    size_t p = 0;
    while (p = str.find(search, p), p != std::string::npos) {
        ref.push_back(p);
        p++;
    }

    CHECK(matches.size() == ref.size());

    if (expectedMatches != -1) {
        CHECK(matches.size() == expectedMatches);
    }

    for (size_t i = 0; i < matches.size(); i++) {
        CHECK(matches[i] == ref[i]);
    }
}

int main() {
    TestSubstring(simple_str,
                  [](const std::string& s, const std::vector<size_t>& sa) {
                      TestSubstringMatches(s, "the", sa, 2);
                  });

    TestSubstring(pangram_str,
                  [](const std::string& s, const std::vector<size_t>& sa) {
                      TestSubstringMatches(s, "t", sa, 2);
                  });

    TestSubstring(rep_str,
                  [](const std::string& s, const std::vector<size_t>& sa) {
                      TestSubstringMatches(s, "aa", sa, 3);
                      TestSubstringMatches(s, "ab", sa, 1);
                      TestSubstringMatches(s, "ddd", sa, 2);
                  });

    TestSubstring(story_str,
                  [](const std::string& s, const std::vector<size_t>& sa) {
                      TestSubstringMatches(s, "machine", sa, 5);
                      TestSubstringMatches(s, "quiet", sa, 1);
                  });

    TestSubstring(fun_seq_str,
                  [](const std::string& s, const std::vector<size_t>& sa) {
                      TestSubstringMatches(s, "abc", sa, 11);
                      TestSubstringMatches(s, "aaaaaaa", sa, 30);
                      TestSubstringMatches(s, "the", sa, 9);
                      TestSubstringMatches(s, "123", sa, 15);
                      TestSubstringMatches(s, "quick", sa, 6);
                  });

    std::ifstream hayfile("../tests/helpers/hay.txt");

    if (hayfile.is_open()) {
        std::string haystack{
            std::istreambuf_iterator<char>(hayfile),
            std::istreambuf_iterator<char>(),
        };

        TestSubstring(haystack, [](const std::string& s,
                                   const std::vector<size_t>& sa) {
            TestSubstringMatches(s, "the", sa, 514);
            TestSubstringMatches(s, "The", sa, 161);
            TestSubstringMatches(s, "e", sa, 4041);
            TestSubstringMatches(s, "machine", sa, 50);
            TestSubstringMatches(s, "quiet", sa, 5);
            TestSubstringMatches(s, "abc", sa, 47);
            TestSubstringMatches(s, "123", sa, 22);
            TestSubstringMatches(s, "quick", sa, 10);
            TestSubstringMatches(s, "DOCUMENT", sa, 1);
            // This string better not be in the haystack...
            TestSubstringMatches(s,
                                 "asdkghjsdmfgsdkhgkjdsghkjwlgsaddjhkgjashbgnjk"
                                 "sghgkajngksjghakjgnajkghas",
                                 sa, 0);
            TestSubstringMatches(s, "e", sa, 4041);
        });
    }

    std::ifstream randfile("../tests/helpers/rand.txt");

    // No random text generated, skipping that test
    if (randfile.is_open()) {
        std::string randstack{
            std::istreambuf_iterator<char>(randfile),
            std::istreambuf_iterator<char>(),
        };

        TestSubstring(randstack,
                      [](const std::string& s, const std::vector<size_t>& sa) {
                          // I generated the file, and looked through it for
                          // some english words, just to have a bit of fun with
                          // it Yes, all these are somewhere in the file It is a
                          // 16 MB file, I am just searching for random strings
                          // in the stack... Stack generation code will be
                          // checked into the codebase

                          TestSubstringMatches(s, "bye", sa, 8);
                          TestSubstringMatches(s, "you", sa, 6);
                          TestSubstringMatches(s, "book", sa, 1);
                      });
    }
    return CheckResult("SubstringTests");
}
