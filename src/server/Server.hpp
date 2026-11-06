#pragma once

#include <cctype>
#include <functional>
#include <map>
#include <string>
#include <vector>

struct ServerResponse {
    long status = 0;
    std::string body;
    // The server's "x-track-note-..." headers, by lowercase name
    std::map<std::string, std::string> headers;
};

/*
 * Requests to the TrackNote server, by path (like "/plugins/list_all").
 * They return false if the server couldn't be reached, and true with the
 * status otherwise. The app sets them once it signs in, so they're empty
 * without an account, and tests set fake ones
 */
struct ServerClient {
    std::function<bool(const std::string& path, ServerResponse& out)> get;
    std::function<bool(const std::string& path, const std::string& body,
                       ServerResponse& out)>
        post;
    // A POST with more headers, each a whole "Name: value" line. For
    // uploads, which send the file as the body
    std::function<bool(const std::string& path, const std::string& body,
                       const std::vector<std::string>& headers,
                       ServerResponse& out)>
        postWithHeaders;

    bool Ready() const { return get && post; }
};

/*
 * Why a request failed, or empty if it got a 200
 */
inline std::string RequestError(bool reached, const ServerResponse& response) {
    if (!reached) {
        return "Couldn't reach the server";
    }
    if (response.status != 200) {
        return "The server couldn't do that (" +
               std::to_string(response.status) + ")";
    }
    return "";
}

/*
 * A name escaped to go in one part of a path. A note in a folder has a /
 * in its name, which can't go in the path as is
 */
inline std::string EscapePathPart(const std::string& part) {
    static const char* kHex = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : part) {
        if (std::isalnum(c) || c == '-' || c == '.' || c == '_' || c == '~') {
            out += static_cast<char>(c);
        } else {
            out += '%';
            out += kHex[c >> 4];
            out += kHex[c & 15];
        }
    }
    return out;
}
