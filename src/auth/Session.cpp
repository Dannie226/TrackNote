#include "auth/Session.hpp"

#include "auth/Wipe.hpp"

#include <utility>

Session::~Session() { Clear(); }

bool Session::Active() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return !token_.empty();
}

void Session::Set(std::string&& token) {
    std::lock_guard<std::mutex> lock(mutex_);
    Wipe(token_);
    token_ = std::move(token);
    expired_ = false;
}

void Session::Clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    Wipe(token_);
}

std::string Session::Release() {
    std::lock_guard<std::mutex> lock(mutex_);
    std::string out = std::move(token_);
    token_.clear();
    return out;
}

void Session::Expire() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (token_.empty()) return; // already signed out, nothing was rejected
    Wipe(token_);
    expired_ = true;
}

bool Session::TakeExpired() {
    std::lock_guard<std::mutex> lock(mutex_);
    bool was = expired_;
    expired_ = false;
    return was;
}

bool Session::AuthHeader(std::string& out) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (token_.empty()) return false;
    out = "Authorization: Bearer ";
    out += token_;
    return true;
}
