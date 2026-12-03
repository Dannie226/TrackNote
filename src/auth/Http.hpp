#pragma once

#include "auth/Session.hpp"

#include <atomic>
#include <cstddef>
#include <map>
#include <string>
#include <vector>

struct HttpResponse {
    long status = 0;
    std::string body;
    std::string error;
    // The value the server set for the session cookie, if it did. Wipe it
    // once it's been handed to a Session
    std::string sessionCookie;
    // The server's own headers (names starting "x-track-note-"), by
    // lowercase name. Others aren't kept
    std::map<std::string, std::string> headers;
    bool cancelled = false; // stopped because the cancel flag was set
    bool timedOut = false;  // ran past HttpOptions::timeoutSeconds
};

struct HttpOptions {
    long timeoutSeconds = 15; // for the whole request
    // When set, the request stops soon after this becomes true
    const std::atomic<bool>* cancel = nullptr;
    // Longer replies are cut off and the request fails, so a bad server
    // can't eat memory. Raise it for downloads like note files
    size_t maxResponseBytes = 64 * 1024;
    // More request headers, each a whole "Name: value" line
    std::vector<std::string> headers;
};

// Initializes libcurl once, thread safe. False if it couldn't start
bool CurlReady();

// GET and POST over https only. They return false, with out.error set, if
// the request couldn't be completed. True means the server answered, so
// check out.status. POST sends body as given and doesn't copy it
// Pass a session to send its id as the session cookie. A contentType, like
// "application/json", is sent as the Content-Type of a POST. If the server
// answers 401 the session is expired, so every authenticated request
// signs the user out when its token stops working
bool HttpsGet(const std::string& url, HttpResponse& out,
              Session* session = nullptr, const HttpOptions& options = {});
bool HttpsPost(const std::string& url, const std::string& body,
               HttpResponse& out, Session* session = nullptr,
               const char* contentType = nullptr,
               const HttpOptions& options = {});
