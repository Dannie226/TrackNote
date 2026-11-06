#include "editor/PageJump.hpp"

#include "Check.hpp"

#include <string>

// Page numbers count from 1, the index it returns from 0
static void TestValidPages() {
    std::string error;
    CHECK(ParsePageNumber("1", 3, error) == 0);
    CHECK(error.empty());
    CHECK(ParsePageNumber("2", 3, error) == 1);
    CHECK(ParsePageNumber("3", 3, error) == 2); // the last page
    CHECK(ParsePageNumber("1", 1, error) == 0); // a note with one page
    CHECK(ParsePageNumber("007", 7, error) == 6); // leading zeros
}

static void TestSpacesAreTrimmed() {
    std::string error;
    CHECK(ParsePageNumber(" 2", 3, error) == 1);
    CHECK(ParsePageNumber("2 ", 3, error) == 1);
    CHECK(ParsePageNumber("   2   ", 3, error) == 1);
    // A space inside the number isn't a number
    CHECK(ParsePageNumber("1 2", 20, error) == -1);
    CHECK(error == "Enter a page number");
}

// A good jump clears the error left by a bad one
static void TestSuccessClearsError() {
    std::string error = "There's no page 9. This note has 3 pages";
    CHECK(ParsePageNumber("2", 3, error) == 1);
    CHECK(error.empty());
}

static void TestNotANumber() {
    const char* inputs[] = {"", "   ", "abc", "2a", "a2", "-1",
                            "+1", "1.5", "1e2", "0x2", "\t2"};
    for (const char* input : inputs) {
        std::string error;
        CHECK(ParsePageNumber(input, 5, error) == -1);
        CHECK(error == "Enter a page number");
    }
}

static void TestOutOfRange() {
    std::string error;
    CHECK(ParsePageNumber("0", 3, error) == -1);
    CHECK(error == "There's no page 0. This note has 3 pages");

    CHECK(ParsePageNumber("4", 3, error) == -1);
    CHECK(error == "There's no page 4. This note has 3 pages");

    // One page is singular
    CHECK(ParsePageNumber("2", 1, error) == -1);
    CHECK(error == "There's no page 2. This note has 1 page");

    // The message shows what was typed, without the spaces
    CHECK(ParsePageNumber("  12 ", 3, error) == -1);
    CHECK(error == "There's no page 12. This note has 3 pages");
}

// Numbers too long for an int are past the end, not a crash
static void TestHugeNumbers() {
    std::string error;
    CHECK(ParsePageNumber("999999999", 3, error) == -1); // 9 digits fits
    CHECK(error.find("There's no page 999999999") == 0);

    CHECK(ParsePageNumber("9999999999", 3, error) == -1); // overflows int
    CHECK(error.find("There's no page 9999999999") == 0);

    CHECK(ParsePageNumber("99999999999999999999999999", 3, error) == -1);
    CHECK(error.find("There's no page") == 0);
}

// A note with no pages has nowhere to jump
static void TestNoPages() {
    std::string error;
    CHECK(ParsePageNumber("1", 0, error) == -1);
    CHECK(error == "There's no page 1. This note has 0 pages");
}

int main() {
    TestValidPages();
    TestSpacesAreTrimmed();
    TestSuccessClearsError();
    TestNotANumber();
    TestOutOfRange();
    TestHugeNumbers();
    TestNoPages();
    return CheckResult("PageJumpTests");
}
