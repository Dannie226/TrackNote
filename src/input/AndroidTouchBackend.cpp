#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

#include "AndroidTouchBackend.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <set>

#include <nlohmann/json.hpp>
#include <openssl/crypto.h>
#include <openssl/rand.h>

namespace {

constexpr size_t maxLine = 4096;
constexpr auto helloTimeout = std::chrono::seconds(5);
constexpr auto idleTimeout = std::chrono::seconds(3);

// Android's MotionEvent actions
enum {
    actionDown,
    actionUp,
    actionMove,
    actionCancel,
    actionPointerDown = 5,
    actionPointerUp
};

// True when there is something to read within 100 ms
bool readable(int s) {
    fd_set set;
    FD_ZERO(&set);
    FD_SET(s, &set);
    timeval wait{0, 100000};
    return select(s + 1, &set, nullptr, nullptr, &wait) > 0;
}

// 8 hex digits: short enough to type, and serve() slows down wrong guesses
std::string makeToken() {
    unsigned char bytes[4];
    if (RAND_bytes(bytes, sizeof(bytes)) != 1)
        return {};
    const char* hex = "0123456789abcdef";
    std::string token;
    for (unsigned char b : bytes) {
        token += hex[b >> 4];
        token += hex[b & 15];
    }
    return token;
}

// True for exactly what makeToken() produces, so a damaged file is replaced
bool validToken(const std::string& token) {
    return token.size() == 8 &&
           std::all_of(token.begin(), token.end(), [](unsigned char c) {
               return std::isdigit(c) || (c >= 'a' && c <= 'f');
           });
}

// $XDG_CONFIG_HOME/TrackNote/phone-pairing-code, or under ~/.config.
// Empty when there's no home folder to put it in
std::filesystem::path tokenFile() {
    std::filesystem::path base;
    if (const char* xdg = std::getenv("XDG_CONFIG_HOME"); xdg && *xdg) {
        base = xdg;
    } else if (const char* home = std::getenv("HOME"); home && *home) {
        base = std::filesystem::path(home) / ".config";
    } else {
        return {};
    }
    return base / "TrackNote" / "phone-pairing-code";
}

// The saved code, or a new one that is saved for next time. A code that
// can't be saved still works, it just changes on the next launch
std::string loadOrCreateToken() {
    const std::filesystem::path path = tokenFile();

    if (!path.empty()) {
        std::ifstream in(path);
        std::string saved;
        if (in >> saved && validToken(saved))
            return saved;
    }

    std::string token = makeToken();
    if (token.empty() || path.empty())
        return token;

    std::error_code ignored;
    std::filesystem::create_directories(path.parent_path(), ignored);

    // Owner-only, since the code is what keeps other devices out
    int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd >= 0) {
        const std::string line = token + "\n";
        if (write(fd, line.data(), line.size()) < 0) {
            // Not saved, so a new code is made next launch
        }
        close(fd);
    }
    return token;
}

} // namespace

AndroidTouchBackend::AndroidTouchBackend() = default;

AndroidTouchBackend::~AndroidTouchBackend() { stop(); }

bool AndroidTouchBackend::start(uint16_t port) {
    stop();
    token_ = loadOrCreateToken();
    if (token_.empty())
        return false;

    int s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0)
        return false;

    int yes = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(port);
    socklen_t size = sizeof(addr);
    if (bind(s, reinterpret_cast<sockaddr*>(&addr), size) != 0 ||
        listen(s, 1) != 0 ||
        getsockname(s, reinterpret_cast<sockaddr*>(&addr), &size) != 0) {
        close(s);
        return false;
    }

    listener_ = s;
    port_ = ntohs(addr.sin_port);
    running_ = true;
    thread_ = std::thread(&AndroidTouchBackend::run, this);
    return true;
}

void AndroidTouchBackend::stop() {
    running_ = false;
    if (thread_.joinable())
        thread_.join();
    if (listener_ >= 0)
        close(listener_);
    listener_ = -1;
    port_ = 0;
    disconnect();
}

// One phone at a time
void AndroidTouchBackend::run() {
    while (running_) {
        if (!readable(listener_))
            continue;
        int client = accept(listener_, nullptr, nullptr);
        if (client < 0)
            continue;
        serve(client);
        disconnect();
        close(client);
    }
}

void AndroidTouchBackend::serve(int client) {
    using Clock = std::chrono::steady_clock;
    const std::string hello = "HELLO " + token_;
    std::string buffer;
    bool paired = false;
    auto deadline = Clock::now() + helloTimeout;

    while (running_ && Clock::now() < deadline) {
        if (!readable(client))
            continue;
        char chunk[512];
        auto n = recv(client, chunk, sizeof(chunk), 0);
        if (n <= 0)
            return;
        buffer.append(chunk, static_cast<size_t>(n));

        size_t end;
        while ((end = buffer.find('\n')) != std::string::npos) {
            std::string line = buffer.substr(0, end);
            buffer.erase(0, end + 1);
            if (!paired) {
                if (line.size() != hello.size() ||
                    CRYPTO_memcmp(line.data(), hello.data(), hello.size()) !=
                        0) {
                    std::this_thread::sleep_for(std::chrono::seconds(1));
                    return;
                }
                if (send(client, "OK\n", 3, MSG_NOSIGNAL) != 3)
                    return;
                paired = true;
            } else if (!line.empty() && !apply(line)) {
                return;
            }
            deadline = Clock::now() + idleTimeout;
        }
        if (buffer.size() > maxLine)
            return;
    }
}

// False if the line is malformed, which drops the connection
bool AndroidTouchBackend::apply(const std::string& line) {
    struct Contact {
        int id;
        float x;
        float y;
    };
    std::vector<Contact> contacts;
    std::set<int> ids;
    float width = 0, height = 0;
    try {
        auto event = nlohmann::json::parse(line);
        int action = event.at("action");
        // Hover and the like don't change which fingers are down
        if (action != actionDown && action != actionUp &&
            action != actionMove && action != actionCancel &&
            action != actionPointerDown && action != actionPointerUp) {
            return true;
        }
        width = event.at("height");
        height = event.at("width");
        if (!(width > 0 && height > 0))
            return false;

        // The event still lists the finger that is lifting
        const auto& pointers = event.at("pointers");
        size_t lifted = action == actionPointerUp
                            ? event.at("actionIndex").get<size_t>()
                            : pointers.size();
        if (action != actionUp && action != actionCancel) {
            for (size_t i = 0; i < pointers.size(); i++) {
                if (i == lifted)
                    continue;
                Contact c{pointers[i].at("id"), pointers[i].at("y"),
                          pointers[i].at("x")};
                c.x = std::clamp(c.x / width, 0.0f, 1.0f);
                c.y = 1.0f - std::clamp(c.y / height, 0.0f, 1.0f);
                if (ids.insert(c.id).second)
                    contacts.push_back(c);
            }
        }
    } catch (const nlohmann::json::exception&) {
        return false;
    }

    std::lock_guard<std::mutex> lock(mutex_);
    info_ = {true, width / 16, height / 16}; // about 400 dpi

    // Fingers no longer listed have lifted. One that was never polled stays
    // for one poll, so a quick tap isn't lost
    for (auto it = active_.begin(); it != active_.end();) {
        if (ids.count(it->first)) {
            ++it;
            continue;
        }
        Finger& finger = fingers_.at(it->second);
        if (finger.unpolled) {
            finger.lifted = true;
        } else {
            fingers_.erase(it->second);
        }
        it = active_.erase(it);
    }

    for (const Contact& c : contacts) {
        auto found = active_.find(c.id);
        if (found == active_.end()) {
            found = active_.emplace(c.id, nextId_).first;
            fingers_[nextId_] = {nextId_, c.x, c.y, true, false};
            nextId_++;
        } else {
            Finger& finger = fingers_.at(found->second);
            finger.x = c.x;
            finger.y = c.y;
        }
    }
    return true;
}

void AndroidTouchBackend::disconnect() {
    std::lock_guard<std::mutex> lock(mutex_);
    fingers_.clear();
    active_.clear();
    info_ = {};
}

bool AndroidTouchBackend::connected() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return info_.found;
}

void AndroidTouchBackend::setEnabled(bool enabled) {
    std::lock_guard<std::mutex> lock(mutex_);
    enabled_ = enabled;
}

TrackpadInfo AndroidTouchBackend::trackpadInfo() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return enabled_ ? info_ : TrackpadInfo{};
}

void AndroidTouchBackend::poll(const InputContext&,
                               std::vector<BrushDetails>& out) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto it = fingers_.begin(); it != fingers_.end();) {
        Finger& finger = it->second;
        if (enabled_) {
            out.push_back(
                {BrushSource::Touchpad, finger.id, finger.x, finger.y});
        }
        finger.unpolled = false;
        it = finger.lifted ? fingers_.erase(it) : std::next(it);
    }
}
