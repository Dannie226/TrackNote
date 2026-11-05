#pragma once

#include <functional>
#include <string>

struct ServerResponse {
    long status = 0;
    std::string body;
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
