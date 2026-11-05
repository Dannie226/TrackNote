#pragma once

#include "auth/Session.hpp"

#include <string>

struct HttpResponse {
    long status = 0;
    std::string body;
    std::string error;
    // The value the server set for the session cookie, if it did. Wipe it
    // once it's been handed to a Session
    std::string sessionCookie;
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
bool HttpsGet(const std::string& url, HttpResponse& out, Session* session = nullptr);
bool HttpsPost(const std::string& url, const std::string& body, HttpResponse& out,
               Session* session = nullptr, const char* contentType = nullptr);
