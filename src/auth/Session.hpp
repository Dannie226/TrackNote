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

    // Appends "Authorization: Bearer <token>" to out. False if signed out.
    // Builds the header here so the token never has to be copied around
    bool AuthHeader(std::string& out) const;

private:
    mutable std::mutex mutex_;
    std::string token_;
};
