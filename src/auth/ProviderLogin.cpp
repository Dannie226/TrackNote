#include "auth/ProviderLogin.hpp"

#include "auth/Http.hpp"
#include "auth/Wipe.hpp"

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <objbase.h>
#include <shellapi.h>
#include <windows.h>
#else
#include <spawn.h>
#include <sys/wait.h>
extern char** environ;
#endif

#include <string>
#include <utility>

namespace {

const char* ProviderName(OAuthProvider provider) {
    switch (provider) {
    case OAuthProvider::Google:
        return "Google";
    case OAuthProvider::Microsoft:
        return "Microsoft";
    case OAuthProvider::Apple:
        return "Apple";
    default:
        return "that provider";
    }
}

/*
 * Opens url in the default browser. url has been checked by
 * ParseProviderUrl, so it's an https link with no spaces, and it's passed
 * as one argument, never through a shell
 */
bool OpenInBrowser(const std::string& url) {
#if defined(_WIN32)
    // ShellExecute wants COM on the calling thread
    HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED |
                                              COINIT_DISABLE_OLE1DDE);
    HINSTANCE result = ShellExecuteA(nullptr, "open", url.c_str(), nullptr,
                                     nullptr, SW_SHOWNORMAL);
    if (SUCCEEDED(com))
        CoUninitialize();
    return reinterpret_cast<INT_PTR>(result) > 32;
#else
#if defined(__APPLE__)
    const char* opener = "open";
#else
    const char* opener = "xdg-open";
#endif
    char* argv[] = {const_cast<char*>(opener), const_cast<char*>(url.c_str()),
                    nullptr};
    pid_t pid = 0;
    if (posix_spawnp(&pid, opener, nullptr, nullptr, argv, environ) != 0) {
        return false;
    }
    // Both hand the link to the browser and exit straight away
    int status = 0;
    if (waitpid(pid, &status, 0) < 0)
        return false;
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
#endif
}

} // namespace

ProviderLogin::~ProviderLogin() { Stop(); }

bool ProviderLogin::Start(OAuthProvider provider, OidcIntent intent,
                          std::string& message) {
    if (EndpointsFor(provider, intent).start.empty()) {
        message = std::string("Signing in with ") + ProviderName(provider) +
                  " isn't available yet";
        return false;
    }
    // Drops a sign-in that's still waiting, e.g. its browser tab was closed
    Stop();

    {
        std::lock_guard<std::mutex> lock(mutex_);
        status_ = "Connecting to the server...";
        message_.clear();
        Wipe(sessionId_);
        succeeded_ = false;
    }
    cancel_ = false;
    done_ = false;
    running_ = true;
    thread_ = std::thread(&ProviderLogin::Run, this, provider, intent);
    message.clear();
    return true;
}

void ProviderLogin::Cancel() { cancel_ = true; }

void ProviderLogin::Stop() {
    cancel_ = true;
    if (thread_.joinable())
        thread_.join();
    running_ = false;
    std::lock_guard<std::mutex> lock(mutex_);
    Wipe(sessionId_);
    succeeded_ = false;
    status_.clear();
    message_.clear();
}

bool ProviderLogin::Busy() const { return running_; }

std::string ProviderLogin::Status() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return status_;
}

bool ProviderLogin::Finished(Session& session, bool& signedIn,
                             std::string& message) {
    if (!running_ || !done_)
        return false;
    thread_.join();
    running_ = false;

    std::lock_guard<std::mutex> lock(mutex_);
    signedIn = succeeded_ && !cancel_;
    if (signedIn) {
        session.Set(std::move(sessionId_));
        message.clear();
    } else {
        message = cancel_ ? "" : message_;
    }
    Wipe(sessionId_);
    status_.clear();
    return true;
}

void ProviderLogin::SetStatus(std::string status) {
    std::lock_guard<std::mutex> lock(mutex_);
    status_ = std::move(status);
}

void ProviderLogin::Fail(std::string message) {
    std::lock_guard<std::mutex> lock(mutex_);
    message_ = std::move(message);
    succeeded_ = false;
}

void ProviderLogin::Run(OAuthProvider provider, OidcIntent intent) {
    const OidcEndpoints endpoints = EndpointsFor(provider, intent);
    const std::string name = ProviderName(provider);

    std::string nonce;
    if (!MakeWaitNonce(nonce)) {
        Fail("Couldn't start signing in (no secure random source)");
        done_ = true;
        return;
    }

    // 1. Ask the server for the provider's sign-in URL
    HttpOptions quick;
    quick.cancel = &cancel_;
    HttpResponse response;
    const std::string startUrl = WithWaitNonce(endpoints.start, nonce);
    bool sent = endpoints.startIsPost
                    ? HttpsPost(startUrl, "", response, nullptr, nullptr, quick)
                    : HttpsGet(startUrl, response, nullptr, quick);
    std::string signInUrl;
    if (!sent) {
        Fail(response.error);
    } else if (response.status != 200) {
        Fail("Couldn't start signing in (server error " +
             std::to_string(response.status) + ")");
    } else if (!ParseProviderUrl(provider, response.body, signInUrl)) {
        Fail("Couldn't start signing in (unexpected server response)");
    }
    if (signInUrl.empty() || cancel_) {
        Wipe(nonce);
        done_ = true;
        return;
    }

    // 2. Send the user to the provider
    if (!OpenInBrowser(signInUrl)) {
        Fail("Couldn't open your browser");
        Wipe(nonce);
        done_ = true;
        return;
    }
    SetStatus("Finish signing in with " + name + " in your browser");

    // 3. Wait for the server to hear back from the provider. The server
    // doesn't give up on its own, so this is what ends a sign-in the user
    // walked away from
    HttpOptions wait;
    wait.timeoutSeconds = kWaitSeconds;
    wait.cancel = &cancel_;
    sent = HttpsPost(WithWaitNonce(endpoints.wait, nonce), "", response,
                     nullptr, nullptr, wait);
    Wipe(nonce);

    std::string sessionId;
    if (!sent) {
        Fail(response.timedOut ? "Signing in timed out. Try again"
                               : response.error);
    } else if (response.status != 200) {
        Fail("Signing in failed (server error " +
             std::to_string(response.status) + ")");
    } else if (!ParseSessionId(response.body, sessionId) ||
               !IsValidSessionId(sessionId)) {
        // The same check password logins get, since it's sent back to the
        // server as the session cookie
        Fail("Signing in didn't finish. Try again");
    } else {
        std::lock_guard<std::mutex> lock(mutex_);
        Wipe(sessionId_);
        sessionId_ = std::move(sessionId);
        succeeded_ = true;
    }
    Wipe(response.body);
    Wipe(sessionId);
    done_ = true;
}
