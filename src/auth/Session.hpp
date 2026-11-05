#pragma once

#include <mutex>
#include <string>

/*
 * The signed-in user's session token. Kept in memory only, wiped when
 * cleared. Safe to use from the autosave thread as well as the UI thread
 */
class Session {
public:
    Session() = default;
    ~Session();
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    bool Active() const;

    // Takes the token (wiping any previous one). An empty token clears
    void Set(std::string&& token);

    // Wipes the token. The server still has to invalidate it on logout
    void Clear();

    // Moves the token out, leaving the session signed out. For handing it
    // to something that outlives the session, like the logout request
    std::string Release();

    // The server turned the token down (a 401). Wipes it and remembers why,
    // so the UI thread can send the user back to the login screen
    void Expire();

    // True once after Expire(), then false until the next one
    bool TakeExpired();

    // Appends "Authorization: Bearer <token>" to out. False if signed out.
    // Builds the header here so the token never has to be copied around
    bool AuthHeader(std::string& out) const;

private:
    mutable std::mutex mutex_;
    std::string token_;
    bool expired_ = false;
};
