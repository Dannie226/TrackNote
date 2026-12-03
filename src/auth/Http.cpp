#include "auth/Http.hpp"

#include "auth/Wipe.hpp"

#include <curl/curl.h>

#include <atomic>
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
        if (c)
            curl_easy_cleanup(c);
    }
};
using CurlPtr = std::unique_ptr<CURL, CurlDeleter>;

// Where the reply goes, and how long it may get
struct BodySink {
    std::string* body;
    size_t limit;
};

size_t WriteCb(char* ptr, size_t size, size_t nmemb, void* userdata) {
    auto* sink = static_cast<BodySink*>(userdata);
    size_t n = size * nmemb;
    if (sink->body->size() + n > sink->limit)
        return 0; // abort transfer
    sink->body->append(ptr, n);
    return n;
}

bool StartsWithNoCase(std::string_view s, std::string_view prefix) {
    if (s.size() < prefix.size())
        return false;
    for (size_t i = 0; i < prefix.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(s[i])) !=
            std::tolower(static_cast<unsigned char>(prefix[i]))) {
            return false;
        }
    }
    return true;
}

// Keeps an "x-track-note-..." header, like a plugin's checksum. A few
// short ones at most, so a bad server can't fill memory with them
void KeepServerHeader(std::string_view line, HttpResponse& response) {
    constexpr size_t kMaxHeaders = 16;
    constexpr size_t kMaxValue = 1024;
    size_t colon = line.find(':');
    if (colon == std::string_view::npos ||
        response.headers.size() >= kMaxHeaders) {
        return;
    }
    std::string name(line.substr(0, colon));
    for (char& c : name) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    std::string_view value = line.substr(colon + 1);
    while (!value.empty() && (value.front() == ' ' || value.front() == '\t')) {
        value.remove_prefix(1);
    }
    size_t end = value.find_first_of("\r\n");
    if (end != std::string_view::npos)
        value = value.substr(0, end);
    if (value.size() <= kMaxValue) {
        response.headers[name] = std::string(value);
    }
}

// Picks the session cookie's value out of "Set-Cookie: TrackNote_SessionID=
// <value>; attributes", and keeps the server's own headers. Nothing else
// is kept. libcurl calls this once per header line, and the line isn't
// null terminated
size_t HeaderCb(char* ptr, size_t size, size_t nitems, void* userdata) {
    constexpr size_t kMaxCookie = 512;
    size_t n = size * nitems;
    std::string_view line(ptr, n);
    auto* response = static_cast<HttpResponse*>(userdata);

    if (StartsWithNoCase(line, "x-track-note-")) {
        KeepServerHeader(line, *response);
        return n;
    }
    if (!StartsWithNoCase(line, "set-cookie:"))
        return n;
    line.remove_prefix(std::strlen("set-cookie:"));
    while (!line.empty() && (line.front() == ' ' || line.front() == '\t')) {
        line.remove_prefix(1);
    }
    const std::string name = std::string(kSessionCookieName) + "=";
    if (line.substr(0, name.size()) != name)
        return n; // case matters in names
    line.remove_prefix(name.size());

    size_t end = line.find_first_of(";\r\n");
    if (end != std::string_view::npos)
        line = line.substr(0, end);
    if (line.size() > kMaxCookie)
        return n;

    Wipe(response->sessionCookie);
    response->sessionCookie.assign(line);
    return n;
}

// Returning non-zero makes libcurl stop the transfer. libcurl calls this
// about once a second even while it's waiting, so cancelling is quick
int ProgressCb(void* clientp, curl_off_t, curl_off_t, curl_off_t, curl_off_t) {
    auto* cancel = static_cast<const std::atomic<bool>*>(clientp);
    return cancel->load() ? 1 : 0;
}

void SetHttpsOptions(CURL* curl, const std::string& url, HttpResponse* response,
                     BodySink* sink, const HttpOptions& options) {
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteCb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, sink);
    curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, HeaderCb);
    curl_easy_setopt(curl, CURLOPT_HEADERDATA, response);

#if LIBCURL_VERSION_NUM >= 0x075500
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "https");
#else
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS,
                     static_cast<long>(CURLPROTO_HTTPS));
#endif
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 0L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);
    curl_easy_setopt(curl, CURLOPT_SSLVERSION,
                     static_cast<long>(CURL_SSLVERSION_TLSv1_2));
#if defined(_WIN32) && defined(CURLSSLOPT_NATIVE_CA)
    // Trust the certificates Windows trusts. MSYS2's libcurl otherwise looks
    // for a CA bundle file relative to its DLL (..\etc\ssl\certs), which
    // isn't there once the DLL is copied next to the exe, so every request
    // failed certificate checks
    curl_easy_setopt(curl, CURLOPT_SSL_OPTIONS,
                     static_cast<long>(CURLSSLOPT_NATIVE_CA));
#endif
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, options.timeoutSeconds);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 7L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "TrackNote");
    if (options.cancel) {
        curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, ProgressCb);
        curl_easy_setopt(curl, CURLOPT_XFERINFODATA,
                         const_cast<std::atomic<bool>*>(options.cancel));
        curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    }
}

bool HttpsRequest(const std::string& url, const std::string* postBody,
                  Session* session, const char* contentType,
                  const HttpOptions& options, HttpResponse& out) {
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

    BodySink sink{&out.body, options.maxResponseBytes};
    SetHttpsOptions(curl.get(), url, &out, &sink, options);
    if (postBody) {
        curl_easy_setopt(curl.get(), CURLOPT_POST, 1L);
        curl_easy_setopt(curl.get(), CURLOPT_POSTFIELDS, postBody->c_str());
        // The large form, since a note file can be bigger than a long
        // holds on Windows
        curl_easy_setopt(curl.get(), CURLOPT_POSTFIELDSIZE_LARGE,
                         static_cast<curl_off_t>(postBody->size()));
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
    for (const std::string& header : options.headers) {
        headers = curl_slist_append(headers, header.c_str());
    }
    if (session) {
        std::string header;
        if (session->AuthHeader(header)) {
            headers = curl_slist_append(headers, header.c_str());
        }
        Wipe(header);
    }
    if (headers)
        curl_easy_setopt(curl.get(), CURLOPT_HTTPHEADER, headers);

    CURLcode rc = curl_easy_perform(curl.get());

    for (curl_slist* node = headers; node; node = node->next) {
        Wipe(node->data, std::strlen(node->data));
    }
    curl_slist_free_all(headers);

    if (rc != CURLE_OK) {
        Wipe(out.body);
        Wipe(out.sessionCookie);
        if (rc == CURLE_ABORTED_BY_CALLBACK) {
            out.cancelled = true;
            out.error = "Cancelled";
            return false;
        }
        out.timedOut = rc == CURLE_OPERATION_TIMEDOUT;
        if (rc == CURLE_OPERATION_TIMEDOUT) {
            out.error = "Connection timed out";
        } else if (rc == CURLE_PEER_FAILED_VERIFICATION ||
                   rc == CURLE_SSL_CACERT_BADFILE ||
                   rc == CURLE_SSL_CONNECT_ERROR) {
            // Says it's the secure connection, not the server being down
            out.error = "Couldn't make a secure connection to the server";
        } else {
            out.error = "Could not connect to the server";
        }
        return false;
    }
    curl_easy_getinfo(curl.get(), CURLINFO_RESPONSE_CODE, &out.status);
    if (session && out.status == 401) {
        session->Expire();
    }
    return true;
}

} // namespace

bool HttpsGet(const std::string& url, HttpResponse& out, Session* session,
              const HttpOptions& options) {
    return HttpsRequest(url, nullptr, session, nullptr, options, out);
}

bool HttpsPost(const std::string& url, const std::string& body,
               HttpResponse& out, Session* session, const char* contentType,
               const HttpOptions& options) {
    return HttpsRequest(url, &body, session, contentType, options, out);
}
