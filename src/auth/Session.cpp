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
}

void Session::Clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    Wipe(token_);
}

bool Session::AuthHeader(std::string& out) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (token_.empty()) return false;
    out = "Authorization: Bearer ";
    out += token_;
    return true;
}
