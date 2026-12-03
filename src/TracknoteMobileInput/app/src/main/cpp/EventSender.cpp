#include "EventSender.h"

#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <chrono>
#include <locale>
#include <sstream>
#include <thread>

#include "AndroidOut.h"

//! Upper bound on unsent events, so a stalled connection can't grow memory
//! without limit
static constexpr size_t kMaxQueued = 1024;

static constexpr auto kReconnectDelay = std::chrono::seconds(1);

//! @return a connected socket, or -1 on failure
static int connectTo(const std::string& host, int port) {
    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    addrinfo* results = nullptr;
    if (getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints,
                    &results) != 0) {
        return -1;
    }

    int fd = -1;
    for (auto* info = results; info; info = info->ai_next) {
        fd = socket(info->ai_family, info->ai_socktype, info->ai_protocol);
        if (fd < 0)
            continue;
        // give up on a wrong address or a lost network instead of waiting
        // minutes
        timeval timeout{3, 0};
        setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
        if (connect(fd, info->ai_addr, info->ai_addrlen) == 0)
            break;
        close(fd);
        fd = -1;
    }
    freeaddrinfo(results);

    if (fd >= 0) {
        // events are small and latency sensitive, so don't let Nagle's
        // algorithm hold them back
        int on = 1;
        setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on));
    }
    return fd;
}

static bool sendAll(int fd, const std::string& data) {
    size_t sent = 0;
    while (sent < data.size()) {
        // MSG_NOSIGNAL: report a closed connection as an error instead of
        // raising SIGPIPE
        auto result =
            ::send(fd, data.data() + sent, data.size() - sent, MSG_NOSIGNAL);
        if (result <= 0)
            return false;
        sent += static_cast<size_t>(result);
    }
    return true;
}

//! Sends the pairing code and waits for the desktop to accept it
static bool pair(int fd, const std::string& code) {
    char reply[3];
    return sendAll(fd, "HELLO " + code + "\n") &&
           recv(fd, reply, sizeof(reply), MSG_WAITALL) == sizeof(reply) &&
           std::string(reply, sizeof(reply)) == "OK\n";
}

EventSender& EventSender::instance() {
    static auto* sender = new EventSender();
    return *sender;
}

void EventSender::setServer(const std::string& host, int port,
                            const std::string& code) {
    std::lock_guard<std::mutex> lock(mutex_);
    host_ = host;
    port_ = port;
    code_ = code;
}

void EventSender::start() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (started_)
        return;
    started_ = true;
    std::thread(&EventSender::run, this).detach();
}

void EventSender::send(const GameActivityMotionEvent& event, int width,
                       int height) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!connected_)
            return;
    }

    auto action = event.action & AMOTION_EVENT_ACTION_MASK;
    auto actionIndex =
        (event.action & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >>
        AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT;

    std::ostringstream json;
    json.imbue(std::locale::classic());
    json << "{\"action\":" << action << ",\"actionIndex\":" << actionIndex
         << ",\"source\":" << event.source << ",\"deviceId\":" << event.deviceId
         << ",\"buttonState\":" << event.buttonState
         << ",\"eventTime\":" << event.eventTime << ",\"width\":" << width
         << ",\"height\":" << height << ",\"pointers\":[";
    for (uint32_t i = 0; i < event.pointerCount; i++) {
        const auto& pointer = event.pointers[i];
        if (i > 0)
            json << ',';
        json << "{\"id\":" << pointer.id
             << ",\"x\":" << GameActivityPointerAxes_getX(&pointer)
             << ",\"y\":" << GameActivityPointerAxes_getY(&pointer)
             << ",\"pressure\":"
             // the accessor isn't const-qualified, but it only reads
             << GameActivityPointerAxes_getAxisValue(
                    const_cast<GameActivityPointerAxes*>(&pointer),
                    AMOTION_EVENT_AXIS_PRESSURE)
             << '}';
    }
    json << "]}\n";

    bool isMove = action == AMOTION_EVENT_ACTION_MOVE ||
                  action == AMOTION_EVENT_ACTION_HOVER_MOVE;

    std::lock_guard<std::mutex> lock(mutex_);
    if (!connected_)
        return;
    if (queue_.size() >= kMaxQueued) {
        // prefer losing a move over losing a down or up, which would leave a
        // pointer stuck
        auto victim = queue_.begin();
        while (victim != queue_.end() && !victim->isMove)
            ++victim;
        queue_.erase(victim != queue_.end() ? victim : queue_.begin());
    }
    queue_.push_back({json.str(), isMove});
    pending_.notify_one();
}

void EventSender::run() {
    while (true) {
        std::string host;
        std::string code;
        int port;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            host = host_;
            port = port_;
            code = code_;
        }

        int fd = host.empty() ? -1 : connectTo(host, port);
        if (fd >= 0 && !pair(fd, code)) {
            close(fd);
            fd = -1;
        }
        if (fd < 0) {
            std::this_thread::sleep_for(kReconnectDelay);
            continue;
        }
        aout << "Connected to " << host << ":" << port << std::endl;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            connected_ = true;
        }

        while (true) {
            std::string line =
                "\n"; // heartbeat, if there's no event within a second
            {
                std::unique_lock<std::mutex> lock(mutex_);
                if (pending_.wait_for(lock, std::chrono::seconds(1),
                                      [this] { return !queue_.empty(); })) {
                    line = std::move(queue_.front().line);
                    queue_.pop_front();
                }
            }
            if (!sendAll(fd, line))
                break;
        }

        close(fd);
        {
            std::lock_guard<std::mutex> lock(mutex_);
            connected_ = false;
            queue_.clear();
        }
        aout << "Disconnected from " << host << ":" << port << std::endl;
        std::this_thread::sleep_for(kReconnectDelay);
    }
}
