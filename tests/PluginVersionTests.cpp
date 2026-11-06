// Plugin versions like 1.4.2 and the dependency ranges that match them

#include "./Check.hpp"
#include "plugins/Version.hpp"

static Version V(int major, int minor, int patch) {
    Version version;
    version.major = major;
    version.minor = minor;
    version.patch = patch;
    return version;
}

static bool Matches(const char* range, int major, int minor, int patch) {
    VersionRange parsed;
    bool ok = ParseVersionRange(range, parsed);
    CHECK(ok);
    return ok && parsed.Matches(V(major, minor, patch));
}

static void TestParsesVersions() {
    Version version;
    CHECK(ParseVersion("1.4.2", version));
    CHECK(version == V(1, 4, 2));
    CHECK(ParseVersion("0.0.0", version));
    CHECK(version == V(0, 0, 0));
    CHECK(ParseVersion("10.20.300", version));
    CHECK(version == V(10, 20, 300));
    CHECK(ParseVersion("999999999.0.0", version));
    CHECK(version.ToString() == "999999999.0.0");
}

static void TestRefusesBadVersions() {
    Version version = V(7, 7, 7);
    const char* bad[] = {"",        "1",          "1.2",       "1.2.3.4",
                         "1.2.",    ".1.2",       "a.b.c",     "1.2.x",
                         "v1.2.3",  " 1.2.3",     "1.2.3 ",    "-1.2.3",
                         "+1.2.3",  "01.2.3",     "1.02.3",    "1.2.03",
                         "1.0.0-beta", "1..2",    "1000000000.0.0"};
    for (const char* text : bad) {
        CHECK(!ParseVersion(text, version));
    }
    CHECK(version == V(7, 7, 7)); // left alone on failure
}

static void TestComparesVersions() {
    CHECK(V(1, 2, 3) < V(1, 2, 4));
    CHECK(V(1, 2, 9) < V(1, 3, 0));
    CHECK(V(1, 9, 9) < V(2, 0, 0));
    CHECK(V(1, 10, 0) >= V(1, 9, 0)); // numbers, not text
    CHECK(!(V(1, 2, 3) < V(1, 2, 3)));
    CHECK(V(1, 2, 3) != V(1, 2, 4));
}

static void TestAnyRange() {
    CHECK(Matches("*", 0, 0, 0));
    CHECK(Matches("*", 99, 1, 2));
}

static void TestExactRange() {
    CHECK(Matches("1.2.0", 1, 2, 0));
    CHECK(!Matches("1.2.0", 1, 2, 1));
    CHECK(!Matches("1.2.0", 1, 1, 9));
}

static void TestAtLeastRange() {
    CHECK(Matches(">=1.2.0", 1, 2, 0));
    CHECK(Matches(">=1.2.0", 1, 9, 0));
    CHECK(Matches(">=1.2.0", 3, 0, 0));
    CHECK(!Matches(">=1.2.0", 1, 1, 9));
}

static void TestCompatibleRange() {
    CHECK(Matches("^1.2.0", 1, 2, 0));
    CHECK(Matches("^1.2.0", 1, 9, 5));
    CHECK(!Matches("^1.2.0", 2, 0, 0));
    CHECK(!Matches("^1.2.0", 1, 1, 9));
    // 0.x keeps MINOR the same too
    CHECK(Matches("^0.3.1", 0, 3, 5));
    CHECK(!Matches("^0.3.1", 0, 4, 0));
    CHECK(!Matches("^0.3.1", 0, 3, 0));
    CHECK(!Matches("^0.3.1", 1, 3, 1));
}

static void TestRefusesBadRanges() {
    VersionRange range;
    const char* bad[] = {"",      "**",      ">1.2.0",   "<=1.2.0", "~1.2.0",
                         ">= 1.2.0", "^",    ">=",       "^1.2",    "1.2",
                         "latest", "=1.2.0", "^^1.2.0",  ">=*"};
    for (const char* text : bad) {
        CHECK(!ParseVersionRange(text, range));
    }
}

int main() {
    TestParsesVersions();
    TestRefusesBadVersions();
    TestComparesVersions();
    TestAnyRange();
    TestExactRange();
    TestAtLeastRange();
    TestCompatibleRange();
    TestRefusesBadRanges();
    return CheckResult("PluginVersionTests");
}
