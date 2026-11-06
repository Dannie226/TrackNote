#include "plugins/Version.hpp"

namespace {

// Keeps every number inside an int
constexpr size_t kMaxDigits = 9;

/*
 * Reads one number of a version from text at pos, moving pos past it
 */
bool ReadNumber(const std::string& text, size_t& pos, int& out) {
    size_t start = pos;
    while (pos < text.size() && text[pos] >= '0' && text[pos] <= '9') {
        pos++;
    }
    size_t digits = pos - start;
    if (digits == 0 || digits > kMaxDigits) {
        return false;
    }
    if (digits > 1 && text[start] == '0') {
        return false;
    }
    out = std::stoi(text.substr(start, digits));
    return true;
}

} // namespace

std::string Version::ToString() const {
    return std::to_string(major) + "." + std::to_string(minor) + "." +
           std::to_string(patch);
}

bool operator==(const Version& a, const Version& b) {
    return a.major == b.major && a.minor == b.minor && a.patch == b.patch;
}

bool operator!=(const Version& a, const Version& b) { return !(a == b); }

bool operator<(const Version& a, const Version& b) {
    if (a.major != b.major) {
        return a.major < b.major;
    }
    if (a.minor != b.minor) {
        return a.minor < b.minor;
    }
    return a.patch < b.patch;
}

bool operator>=(const Version& a, const Version& b) { return !(a < b); }

bool ParseVersion(const std::string& text, Version& version) {
    Version parsed;
    size_t pos = 0;
    if (!ReadNumber(text, pos, parsed.major) || pos >= text.size() ||
        text[pos++] != '.' || !ReadNumber(text, pos, parsed.minor) ||
        pos >= text.size() || text[pos++] != '.' ||
        !ReadNumber(text, pos, parsed.patch) || pos != text.size()) {
        return false;
    }
    version = parsed;
    return true;
}

bool VersionRange::Matches(const Version& candidate) const {
    switch (kind) {
    case Kind::Any:
        return true;
    case Kind::Exact:
        return candidate == version;
    case Kind::AtLeast:
        return candidate >= version;
    case Kind::Compatible:
        if (candidate < version || candidate.major != version.major) {
            return false;
        }
        return version.major != 0 || candidate.minor == version.minor;
    }
    return false;
}

bool ParseVersionRange(const std::string& text, VersionRange& range) {
    VersionRange parsed;
    std::string rest = text;
    if (text == "*") {
        range = parsed;
        return true;
    }
    if (text.rfind(">=", 0) == 0) {
        parsed.kind = VersionRange::Kind::AtLeast;
        rest = text.substr(2);
    } else if (text.rfind('^', 0) == 0) {
        parsed.kind = VersionRange::Kind::Compatible;
        rest = text.substr(1);
    } else {
        parsed.kind = VersionRange::Kind::Exact;
    }
    if (!ParseVersion(rest, parsed.version)) {
        return false;
    }
    range = parsed;
    return true;
}
