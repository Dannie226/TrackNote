#pragma once

#include "auth/Auth.hpp"
#include "auth/Oidc.hpp"
#include "auth/Session.hpp"

#include <atomic>
#include <mutex>
#include <string>
#include <thread>

/*
 * Signs in with a provider's account on a background thread, so the
 * login screen keeps drawing while the user is in the browser:
 *
 *   1. Makes an oidc_wait_nonce and asks the server for the sign-in URL
 *   2. Opens that URL in the default browser
 *   3. Waits on the server until the user finishes, and takes the
 *      session id it answers with
 *
 * Start, Cancel, Busy, Status and Finished are for the UI thread.
 * The session is only touched from Finished, on the UI thread
 */
class ProviderLogin {
public:
    ProviderLogin() = default;
    ~ProviderLogin(); // cancels and waits for the thread
    ProviderLogin(const ProviderLogin&) = delete;
    ProviderLogin& operator=(const ProviderLogin&) = delete;

    /*
     * Starts signing in. A sign-in that's still waiting is dropped first,
     * so the user can pick again after closing the browser tab. False,
     * with message set, if the provider isn't supported yet
     */
    bool Start(OAuthProvider provider, OidcIntent intent,
               std::string& message);

    // Stops the sign-in. Finished then reports it as cancelled
    void Cancel();

    /*
     * Stops the sign-in and waits for the thread, without reporting it
     * through Finished. For when the user does something else instead.
     * Takes well under a second, libcurl checks the cancel flag often
     */
    void Stop();

    // A sign-in is running and hasn't been collected by Finished yet
    bool Busy() const;

    // What to show the user while it's busy
    std::string Status() const;

    /*
     * Call every frame. Returns true once, when the sign-in has ended.
     * signedIn says whether the session was set. message is what to
     * tell the user, empty on success or when cancelled
     */
    bool Finished(Session& session, bool& signedIn, std::string& message);

    // How long the server is waited on for the user to finish
    static constexpr long kWaitSeconds = 5 * 60;

private:
    void Run(OAuthProvider provider, OidcIntent intent);
    void SetStatus(std::string status);
    void Fail(std::string message);

    std::thread thread_;
    std::atomic<bool> cancel_{false};
    std::atomic<bool> running_{false}; // started and not collected yet
    std::atomic<bool> done_{false};    // the thread has finished its work

    mutable std::mutex mutex_; // guards everything below
    std::string status_;
    std::string message_;
    std::string sessionId_;
    bool succeeded_ = false;
};
