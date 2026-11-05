#include "auth/Http.hpp"

#include "auth/Wipe.hpp"

#include <curl/curl.h>

#include <cctype>
#include <cstring>
#include <memory>
#include <string>
#include <string_view>

bool CurlReady() {
    // We do it here as a static to make it thread safe
    // so curl is only initialized once
    static const bool ok = (curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK);
    return ok;
}

namespace {

struct CurlDeleter {
    void operator()(CURL* c) const {
        if (c) curl_easy_cleanup(c);
    }
};
using CurlPtr = std::unique_ptr<CURL, CurlDeleter>;

size_t WriteCb(char* ptr, size_t size, size_t nmemb, void* userdata) {
    constexpr size_t kMaxResponse = 64 * 1024;  // don't let a bad server eat memory
    auto* out = static_cast<std::string*>(userdata);
    size_t n = size * nmemb;
    if (out->size() + n > kMaxResponse) return 0;  // abort transfer
    out->append(ptr, n);
    return n;
}

// Picks the session cookie's value out of "Set-Cookie: TrackNote_SessionID=
// <value>; attributes". Nothing else the server sets is kept. libcurl calls
// this once per header line, and the line isn't null terminated
size_t HeaderCb(char* ptr, size_t size, size_t nitems, void* userdata) {
    constexpr size_t kMaxCookie = 512;
    size_t n = size * nitems;
    std::string_view line(ptr, n);

    auto startsWithNoCase = [](std::string_view s, std::string_view prefix) {
        if (s.size() < prefix.size()) return false;
        for (size_t i = 0; i < prefix.size(); ++i) {
            if (std::tolower(static_cast<unsigned char>(s[i])) !=
                std::tolower(static_cast<unsigned char>(prefix[i]))) {
                return false;
            }
        }
        return true;
    };

    if (!startsWithNoCase(line, "set-cookie:")) return n;
    line.remove_prefix(std::strlen("set-cookie:"));
    while (!line.empty() && (line.front() == ' ' || line.front() == '\t')) {
        line.remove_prefix(1);
    }
    const std::string name = std::string(kSessionCookieName) + "=";
    if (line.substr(0, name.size()) != name) return n; // case matters in names
    line.remove_prefix(name.size());

    size_t end = line.find_first_of(";\r\n");
    if (end != std::string_view::npos) line = line.substr(0, end);
    if (line.size() > kMaxCookie) return n;

    auto* out = static_cast<std::string*>(userdata);
    Wipe(*out);
    out->assign(line);
    return n;
}

void SetHttpsOptions(CURL* curl, const std::string& url, HttpResponse* response) {
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteCb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response->body);
    curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, HeaderCb);
    curl_easy_setopt(curl, CURLOPT_HEADERDATA, &response->sessionCookie);

#if LIBCURL_VERSION_NUM >= 0x075500
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "https");
#else
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS, static_cast<long>(CURLPROTO_HTTPS));
#endif
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 0L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);
    curl_easy_setopt(curl, CURLOPT_SSLVERSION, static_cast<long>(CURL_SSLVERSION_TLSv1_2));
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 15L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 7L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "TrackNote");
}

bool HttpsRequest(const std::string& url, const std::string* postBody, Session* session,
                  const char* contentType, HttpResponse& out) {
    out = {};
    if (!CurlReady()) {
        out.error = "Could not initialize networking";
        return false;
    }
    CurlPtr curl(curl_easy_init());
    if (!curl) {
        out.error = "Could not initialize networking";
        return false;
    }

    SetHttpsOptions(curl.get(), url, &out);
    if (postBody) {
        curl_easy_setopt(curl.get(), CURLOPT_POST, 1L);
        curl_easy_setopt(curl.get(), CURLOPT_POSTFIELDS, postBody->c_str());
        curl_easy_setopt(curl.get(), CURLOPT_POSTFIELDSIZE, static_cast<long>(postBody->size()));
    } else {
        curl_easy_setopt(curl.get(), CURLOPT_HTTPGET, 1L);
    }

    // The header list isn't copied by libcurl, so it has to outlive the
    // request. The cookie node holds a copy of the id that gets wiped after
    curl_slist* headers = nullptr;
    if (postBody && contentType) {
        std::string header = std::string("Content-Type: ") + contentType;
        headers = curl_slist_append(headers, header.c_str());
    }
    if (session) {
        std::string header;
        if (session->AuthHeader(header)) {
            headers = curl_slist_append(headers, header.c_str());
        }
        Wipe(header);
    }
    if (headers) curl_easy_setopt(curl.get(), CURLOPT_HTTPHEADER, headers);

    CURLcode rc = curl_easy_perform(curl.get());

    for (curl_slist* node = headers; node; node = node->next) {
        Wipe(node->data, std::strlen(node->data));
    }
    curl_slist_free_all(headers);

    if (rc != CURLE_OK) {
        Wipe(out.body);
        Wipe(out.sessionCookie);
        out.error = (rc == CURLE_OPERATION_TIMEDOUT)
            ? "Connection timed out"
            : "Could not connect to the server";
        return false;
    }
    curl_easy_getinfo(curl.get(), CURLINFO_RESPONSE_CODE, &out.status);
    if (session && out.status == 401) {
        session->Expire();
    }
    return true;
}

}  // namespace

bool HttpsGet(const std::string& url, HttpResponse& out, Session* session) {
    return HttpsRequest(url, nullptr, session, nullptr, out);
}

bool HttpsPost(const std::string& url, const std::string& body, HttpResponse& out,
               Session* session, const char* contentType) {
    return HttpsRequest(url, &body, session, contentType, out);
}
