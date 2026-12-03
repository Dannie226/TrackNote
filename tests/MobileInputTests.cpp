#include "input/AndroidTouchBackend.h"

#include "Check.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <locale>
#include <sstream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

/*
 * Basic checks on what the phone sends the desktop: ordinary touches come
 * out as fingers on the pad, and odd input is ignored or hung up on without
 * leaving anything behind.
 *
 * A fake phone talks to a real AndroidTouchBackend over loopback, with
 * events in the format the Android app sends. The pairing code is kept in a
 * temporary folder, never the real config.
 */

namespace fs = std::filesystem;

namespace {

// The phone held upright: width is its x extent, height its y extent
constexpr int kWidth = 1080;
constexpr int kHeight = 2400;

// Android's MotionEvent actions
enum { kDown = 0, kUp = 1, kMove = 2, kCancel = 3, kPointerDown = 5, kPointerUp = 6, kHover = 7 };

struct Touch {
    int id;
    float x; // phone pixels
    float y;
};

bool Near(double a, double b) { return std::abs(a - b) < 1e-3; }

// Waits for the backend's thread, up to a few seconds
bool WaitFor(const std::function<bool()>& done) {
    auto end = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (std::chrono::steady_clock::now() < end) {
        if (done()) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return done();
}

// The pairing code is saved in the config folder, so point that at a
// temporary one
class TempConfig {
  public:
    TempConfig() {
        if (const char* old = std::getenv("XDG_CONFIG_HOME")) {
            old_ = old;
            had_ = true;
        }
        std::string pattern =
            (fs::temp_directory_path() / "tracknote-mobile-XXXXXX").string();
        pattern.push_back('\0');
        CHECK(mkdtemp(pattern.data()) != nullptr);
        dir_ = pattern.c_str();
        setenv("XDG_CONFIG_HOME", dir_.c_str(), 1);
    }
    ~TempConfig() {
        if (had_) {
            setenv("XDG_CONFIG_HOME", old_.c_str(), 1);
        } else {
            unsetenv("XDG_CONFIG_HOME");
        }
        std::error_code ignored;
        fs::remove_all(dir_, ignored);
    }

  private:
    std::string dir_, old_;
    bool had_ = false;
};

// The Android app, as far as the desktop can tell
class Phone {
  public:
    explicit Phone(uint16_t port) {
        fd_ = socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(port);
        inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
        // Shorter than the backend's own 3 second idle timeout, so a phone
        // that was hung up on deliberately can be told from one that was
        // just left idle
        timeval timeout{2, 0};
        setsockopt(fd_, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
        CHECK(connect(fd_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0);
    }
    ~Phone() { Close(); }
    Phone(const Phone&) = delete;
    Phone& operator=(const Phone&) = delete;

    void Close() {
        if (fd_ >= 0) {
            close(fd_);
            fd_ = -1;
        }
    }

    void Send(const std::string& text) { send(fd_, text.data(), text.size(), MSG_NOSIGNAL); }

    bool Pair(const std::string& code) {
        Send("HELLO " + code + "\n");
        char reply[3];
        return recv(fd_, reply, 3, MSG_WAITALL) == 3 && std::string(reply, 3) == "OK\n";
    }

    // True once the desktop has hung up
    bool WaitClosed() {
        char byte;
        while (true) {
            ssize_t n = recv(fd_, &byte, 1, 0);
            if (n == 0) {
                return true;
            }
            if (n < 0) {
                return errno == ECONNRESET; // a timeout means it never hung up
            }
        }
    }

    void Event(int action, int index, const std::vector<Touch>& touches,
               int width = kWidth, int height = kHeight) {
        std::ostringstream json;
        json.imbue(std::locale::classic());
        json << "{\"action\":" << action << ",\"actionIndex\":" << index
             << ",\"width\":" << width << ",\"height\":" << height
             << ",\"pointers\":[";
        for (size_t i = 0; i < touches.size(); i++) {
            json << (i ? "," : "") << "{\"id\":" << touches[i].id
                 << ",\"x\":" << touches[i].x << ",\"y\":" << touches[i].y
                 << ",\"pressure\":1}";
        }
        json << "]}\n";
        Send(json.str());
    }

  private:
    int fd_ = -1;
};

uint16_t StartListening(AndroidTouchBackend& backend) {
    CHECK(backend.start(0)); // any free port
    return backend.port();
}

// A listening backend and a phone that has paired with it
struct Setup {
    TempConfig config;
    AndroidTouchBackend backend;
    Phone phone;

    Setup() : phone(StartListening(backend)) { CHECK(phone.Pair(backend.token())); }

    // The fingers on the pad right now
    std::vector<BrushDetails> Fingers() {
        std::vector<BrushDetails> out;
        backend.poll(InputContext{}, out);
        return out;
    }

    bool WaitForFingers(size_t count, std::vector<BrushDetails>* out = nullptr) {
        std::vector<BrushDetails> last;
        bool ok = WaitFor([&] {
            last = Fingers();
            return last.size() == count;
        });
        if (out) {
            *out = last;
        }
        return ok;
    }
};

// ---------------------------------------------------------------------------
// Ordinary input

void TestRightCodePairs() {
    Setup s;
    CHECK(!s.backend.connected());
    s.phone.Event(kDown, 0, {{0, 540, 1200}});
    CHECK(WaitFor([&] { return s.backend.connected(); }));
}

void TestOneFingerDownMoveUp() {
    Setup s;
    std::vector<BrushDetails> fingers;

    // The middle of the phone is the middle of the pad
    s.phone.Event(kDown, 0, {{0, kWidth / 2.0f, kHeight / 2.0f}});
    CHECK(s.WaitForFingers(1, &fingers));
    CHECK(fingers[0].source == BrushSource::Touchpad);
    CHECK(Near(fingers[0].x, 0.5) && Near(fingers[0].y, 0.5));

    // Down the phone is right on the pad
    s.phone.Event(kMove, 0, {{0, kWidth / 2.0f, kHeight * 0.75f}});
    CHECK(WaitFor([&] {
        auto now = s.Fingers();
        return now.size() == 1 && Near(now[0].x, 0.75) && Near(now[0].y, 0.5);
    }));

    s.phone.Event(kUp, 0, {{0, kWidth / 2.0f, kHeight * 0.75f}});
    CHECK(s.WaitForFingers(0));
}

void TestTwoFingersThenOneLifts() {
    Setup s;
    std::vector<Touch> both = {{0, 300, 600}, {1, 800, 1800}};
    s.phone.Event(kDown, 0, {both[0]});
    s.phone.Event(kPointerDown, 1, both);
    std::vector<BrushDetails> fingers;
    CHECK(s.WaitForFingers(2, &fingers));
    CHECK(fingers[0].id != fingers[1].id);

    // The lifting event still lists the finger that is going
    s.phone.Event(kPointerUp, 0, both);
    CHECK(s.WaitForFingers(1));
    s.phone.Event(kUp, 0, {both[1]});
    CHECK(s.WaitForFingers(0));
}

void TestCancelClearsFingers() {
    Setup s;
    std::vector<Touch> both = {{0, 300, 600}, {1, 800, 1800}};
    s.phone.Event(kDown, 0, {both[0]});
    s.phone.Event(kPointerDown, 1, both);
    CHECK(s.WaitForFingers(2));
    s.phone.Event(kCancel, 0, both);
    CHECK(s.WaitForFingers(0));
}

void TestHangingUpClearsFingers() {
    Setup s;
    s.phone.Event(kDown, 0, {{0, 540, 1200}});
    CHECK(s.WaitForFingers(1));
    CHECK(s.backend.connected());

    s.phone.Close();
    CHECK(WaitFor([&] { return !s.backend.connected(); }));
    CHECK(s.Fingers().empty());
}

// ---------------------------------------------------------------------------
// Odd input

void TestWrongCodeIsRejected() {
    TempConfig config;
    AndroidTouchBackend backend;
    CHECK(backend.start(0));
    std::string wrong = backend.token();
    wrong[0] = wrong[0] == 'a' ? 'b' : 'a';

    Phone phone(backend.port());
    CHECK(!phone.Pair(wrong));
    CHECK(phone.WaitClosed());
    CHECK(!backend.connected());
}

void TestEventBeforePairingIsRejected() {
    TempConfig config;
    AndroidTouchBackend backend;
    CHECK(backend.start(0));
    Phone phone(backend.port());
    phone.Event(kDown, 0, {{0, 540, 1200}});
    CHECK(phone.WaitClosed());
    CHECK(!backend.connected());
}

void TestMalformedInputHangsUp() {
    const char* bad[] = {
        "this is not json\n",
        "{}\n",
        // No pointers
        "{\"action\":2,\"width\":1080,\"height\":2400}\n",
        // A pointer with no position
        "{\"action\":2,\"width\":1080,\"height\":2400,\"pointers\":[{\"id\":0}]}\n",
        // A finger lifting, without saying which
        "{\"action\":6,\"width\":1080,\"height\":2400,"
        "\"pointers\":[{\"id\":0,\"x\":1,\"y\":1},{\"id\":1,\"x\":2,\"y\":2}]}\n",
    };
    for (const char* line : bad) {
        Setup s;
        s.phone.Send(line);
        CHECK(s.phone.WaitClosed());
        CHECK(s.Fingers().empty());
        CHECK(!s.backend.connected());
    }
}

void TestBadPhoneSizeHangsUp() {
    for (auto [w, h] : {std::pair{0, kHeight}, std::pair{kWidth, 0}, std::pair{-5, kHeight}}) {
        Setup s;
        s.phone.Event(kMove, 0, {{0, 10, 10}}, w, h);
        CHECK(s.phone.WaitClosed());
        CHECK(s.Fingers().empty());
    }
}

void TestOversizedLineHangsUp() {
    Setup s;
    s.phone.Send(std::string(6000, 'a')); // no newline
    CHECK(s.phone.WaitClosed());
}

void TestOutOfRangeIsClamped() {
    Setup s;
    s.phone.Event(kDown, 0, {{0, -50, 3000}});
    std::vector<BrushDetails> fingers;
    CHECK(s.WaitForFingers(1, &fingers));
    CHECK(fingers[0].x >= 0 && fingers[0].x <= 1);
    CHECK(fingers[0].y >= 0 && fingers[0].y <= 1);
}

void TestHoverAndUnknownActionsAreIgnored() {
    Setup s;
    s.phone.Event(kHover, 0, {{3, 100, 100}});
    s.phone.Event(99, 0, {{4, 200, 200}});
    // Nothing to wait for, since nothing should happen. Give the backend a
    // moment, then look before another event can replace what it holds
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    CHECK(s.Fingers().empty());
    CHECK(!s.backend.connected());

    // And a real touch still works afterwards
    s.phone.Event(kDown, 0, {{0, 540, 1200}});
    CHECK(s.WaitForFingers(1));
}

void TestRepeatedIdCountsOnce() {
    Setup s;
    s.phone.Event(kDown, 0, {{0, 300, 600}, {0, 800, 1800}});
    std::vector<BrushDetails> fingers;
    CHECK(s.WaitForFingers(1, &fingers));
    // The first one listed is the finger
    CHECK(Near(fingers[0].x, 600.0 / kHeight));
    CHECK(Near(fingers[0].y, 1.0 - 300.0 / kWidth));
}

void TestBlankLinesAreIgnored() {
    Setup s;
    s.phone.Send("\n\n\n"); // the phone's heartbeat
    s.phone.Event(kDown, 0, {{0, 540, 1200}});
    CHECK(s.WaitForFingers(1));
}

} // namespace

int main() {
    TestRightCodePairs();
    TestOneFingerDownMoveUp();
    TestTwoFingersThenOneLifts();
    TestCancelClearsFingers();
    TestHangingUpClearsFingers();

    TestWrongCodeIsRejected();
    TestEventBeforePairingIsRejected();
    TestMalformedInputHangsUp();
    TestBadPhoneSizeHangsUp();
    TestOversizedLineHangsUp();
    TestOutOfRangeIsClamped();
    TestHoverAndUnknownActionsAreIgnored();
    TestRepeatedIdCountsOnce();
    TestBlankLinesAreIgnored();

    return CheckResult("MobileInputTests");
}
