#pragma once

#include "auth/Session.hpp"

#include <atomic>
#include <string>

struct HttpResponse {
    long status = 0;
    std::string body;
    std::string error;
    bool cancelled = false; // stopped because the cancel flag was set
    bool timedOut = false;  // ran past HttpOptions::timeoutSeconds
};

struct HttpOptions {
    long timeoutSeconds = 15; // for the whole request
    // When set, the request stops soon after this becomes true
    const std::atomic<bool>* cancel = nullptr;
};

// Initializes libcurl once, thread safe. False if it couldn't start
bool CurlReady();

// GET and POST over https only. They return false, with out.error set, if
// the request couldn't be completed. True means the server answered, so
// check out.status. POST sends body as given and doesn't copy it
// Pass a session to send its token as a bearer header
bool HttpsGet(const std::string& url, HttpResponse& out, const Session* session = nullptr,
              const HttpOptions& options = {});
bool HttpsPost(const std::string& url, const std::string& body, HttpResponse& out,
               const Session* session = nullptr, const HttpOptions& options = {});
