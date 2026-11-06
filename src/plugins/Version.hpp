#pragma once

#include <string>

/*
 * A plugin version, MAJOR.MINOR.PATCH like 1.4.2.
 * PluginFormat.md explains what each number means to plugin authors
 */
struct Version {
    int major = 0;
    int minor = 0;
    int patch = 0;

    std::string ToString() const;
};

bool operator==(const Version& a, const Version& b);
bool operator!=(const Version& a, const Version& b);
bool operator<(const Version& a, const Version& b);
bool operator>=(const Version& a, const Version& b);

/*
 * Reads "1.4.2" into version. Returns false, leaving version unchanged,
 * for anything else: missing numbers, signs, spaces, leading zeros like
 * "1.02.0" (so each version has one spelling), pre-release tags like
 * "1.0.0-beta", or numbers over 9 digits
 */
bool ParseVersion(const std::string& text, Version& version);

/*
 * The versions of a dependency that work, from plugin.json
 */
struct VersionRange {
    enum class Kind {
        Any,        // *
        Exact,      // 1.2.0
        AtLeast,    // >=1.2.0
        Compatible, // ^1.2.0: at least 1.2.0 with the same MAJOR
    };

    Kind kind = Kind::Any;
    Version version; // unused for Any

    /*
     * For Compatible, a 0.x version must also keep MINOR the same,
     * since 0.x versions may break things at any release
     */
    bool Matches(const Version& candidate) const;
};

/*
 * Reads "*", "1.2.0", ">=1.2.0" or "^1.2.0" into range.
 * Returns false, leaving range unchanged, for anything else
 */
bool ParseVersionRange(const std::string& text, VersionRange& range);
