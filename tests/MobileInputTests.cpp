#include "input/AndroidTouchBackend.h"
#include "input/InputManager.h"

#include "Check.hpp"

#include <GLFW/glfw3.h>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iomanip>
#include <locale>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

/*
 * The phone touchpad, desktop side: the pairing code and where it is kept,
 * the protocol the Android app speaks, how the phone's coordinates become
 * pad coordinates, how fingers come and go, and the gestures that come out
 * of them through InputManager.
 *
 * A fake phone talks to a real AndroidTouchBackend over loopback, with
 * events in the format EventSender.cpp in the Android app sends. Config
 * files go in a temporary folder, never the real one. GLFW is only for its
 * clock, on the null platform, so no display is needed.
 */

namespace fs = std::filesystem;

namespace {

// The phone held upright: width is its x extent, height its y extent, as
// the app sends them
constexpr float kPhoneWidth = 1080.0f;
constexpr float kPhoneHeight = 2400.0f;

// Android's MotionEvent actions, with the pointer index sent separately as
// actionIndex, like the app does
enum Action {
    kDown = 0,
    kUp = 1,
    kMove = 2,
    kCancel = 3,
    kPointerDown = 5,
    kPointerUp = 6,
    kHoverMove = 7,
};

struct P {
    int id;
    float x; // phone pixels
    float y;
};

bool Near(double a, double b, double eps = 1e-4) {
    return std::abs(a - b) <= eps;
}

#define CHECK_NEAR(a, b, eps)                                                  \
    do {                                                                       \
        if (!Near((a), (b), (eps))) {                                          \
            std::fprintf(stderr, "%s:%d: CHECK_NEAR failed: %s = %g, %s = %g\n", \
                         __FILE__, __LINE__, #a, (double)(a), #b,              \
                         (double)(b));                                         \
            ++checkFailures;                                                   \
        }                                                                      \
    } while (0)

// Where the phone's finger lands on the pad. The phone's y axis becomes the
// pad's x axis, and its x axis the pad's y, flipped, so the phone's top edge
// is the pad's left edge
std::pair<float, float> PadOf(const P& p, float width = kPhoneWidth,
                              float height = kPhoneHeight) {
    float x = std::clamp(p.y / height, 0.0f, 1.0f);
    float y = 1.0f - std::clamp(p.x / width, 0.0f, 1.0f);
    return {x, y};
}

// Waits for something another thread does, up to a few seconds
bool WaitFor(const std::function<bool()>& done, int timeoutMs = 3000) {
    auto end = std::chrono::steady_clock::now() +
               std::chrono::milliseconds(timeoutMs);
    while (std::chrono::steady_clock::now() < end) {
        if (done()) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return done();
}

bool IsToken(const std::string& s) {
    return s.size() == 8 &&
           std::all_of(s.begin(), s.end(), [](unsigned char c) {
               return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
           });
}

std::string ReadFile(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

std::string Trim(std::string s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) {
        s.pop_back();
    }
    return s;
}

void WriteFile(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << text;
}

// Sets an environment variable for a while, then puts it back
class EnvVar {
  public:
    explicit EnvVar(const char* name) : name_(name) {
        if (const char* old = std::getenv(name)) {
            old_ = old;
        }
    }
    ~EnvVar() {
        if (old_) {
            setenv(name_.c_str(), old_->c_str(), 1);
        } else {
            unsetenv(name_.c_str());
        }
    }
    void Set(const std::string& value) { setenv(name_.c_str(), value.c_str(), 1); }
    void Unset() { unsetenv(name_.c_str()); }

  private:
    std::string name_;
    std::optional<std::string> old_;
};

// A fresh folder as the config home, so the real one is never touched
class ConfigHome {
  public:
    ConfigHome() : xdg_("XDG_CONFIG_HOME"), home_("HOME") {
        std::string pattern =
            (fs::temp_directory_path() / "tracknote-mobile-XXXXXX").string();
        std::vector<char> buffer(pattern.begin(), pattern.end());
        buffer.push_back('\0');
        CHECK(mkdtemp(buffer.data()) != nullptr);
        dir_ = buffer.data();
        xdg_.Set(dir_.string());
    }
    ~ConfigHome() {
        std::error_code ignored;
        fs::remove_all(dir_, ignored);
    }
    const fs::path& dir() const { return dir_; }
    fs::path TokenFile() const { return dir_ / "TrackNote" / "phone-pairing-code"; }
    EnvVar& xdg() { return xdg_; }
    EnvVar& home() { return home_; }

  private:
    fs::path dir_;
    EnvVar xdg_;
    EnvVar home_;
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
        timeval timeout{3, 0};
        setsockopt(fd_, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
        if (connect(fd_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
            close(fd_);
            fd_ = -1;
        }
        CHECK(fd_ >= 0);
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

    void Send(const std::string& text) {
        if (fd_ >= 0) {
            send(fd_, text.data(), text.size(), MSG_NOSIGNAL);
        }
    }

    // The three bytes of "OK\n", or nothing if the desktop hung up
    std::string ReadReply() {
        char reply[3];
        ssize_t n = recv(fd_, reply, sizeof(reply), MSG_WAITALL);
        return n == static_cast<ssize_t>(sizeof(reply)) ? std::string(reply, 3)
                                                        : std::string();
    }

    bool Pair(const std::string& code) {
        Send("HELLO " + code + "\n");
        return ReadReply() == "OK\n";
    }

    // True once the desktop has hung up on this phone
    bool WaitClosed() {
        char byte;
        while (true) {
            ssize_t n = recv(fd_, &byte, 1, 0);
            if (n == 0) {
                return true;
            }
            if (n < 0) {
                // A reset counts, a timeout means it never hung up
                return errno == ECONNRESET;
            }
        }
    }

    static std::string Line(int action, int index, const std::vector<P>& pointers,
                            float width = kPhoneWidth,
                            float height = kPhoneHeight) {
        std::ostringstream json;
        json.imbue(std::locale::classic());
        json << std::setprecision(9);
        json << "{\"action\":" << action << ",\"actionIndex\":" << index
             << ",\"source\":4098,\"deviceId\":5,\"buttonState\":0"
             << ",\"eventTime\":1,\"width\":" << width
             << ",\"height\":" << height << ",\"pointers\":[";
        for (size_t i = 0; i < pointers.size(); i++) {
            if (i > 0) {
                json << ',';
            }
            json << "{\"id\":" << pointers[i].id << ",\"x\":" << pointers[i].x
                 << ",\"y\":" << pointers[i].y << ",\"pressure\":1}";
        }
        json << "]}\n";
        return json.str();
    }

    void Event(int action, int index, const std::vector<P>& pointers,
               float width = kPhoneWidth, float height = kPhoneHeight) {
        Send(Line(action, index, pointers, width, height));
    }

  private:
    int fd_ = -1;
};

// A backend that is listening, with its config in a temporary folder
struct Server {
    ConfigHome config;
    AndroidTouchBackend backend;

    Server() { CHECK(backend.start(0)); }
};

std::vector<BrushDetails> PollOnce(AndroidTouchBackend& backend) {
    std::vector<BrushDetails> out;
    backend.poll(InputContext{}, out);
    return out;
}

// Polls until this many fingers are down. They stay put, so polling
// doesn't change what's there
bool WaitForFingers(AndroidTouchBackend& backend, size_t count,
                    std::vector<BrushDetails>* out = nullptr) {
    std::vector<BrushDetails> last;
    bool ok = WaitFor([&] {
        last = PollOnce(backend);
        return last.size() == count;
    });
    if (out) {
        *out = last;
    }
    return ok;
}

// The pad positions the backend reports match these phone fingers
bool MatchesPad(const std::vector<BrushDetails>& got, const std::vector<P>& want) {
    if (got.size() != want.size()) {
        return false;
    }
    for (const P& w : want) {
        auto [x, y] = PadOf(w);
        bool found = false;
        for (const BrushDetails& g : got) {
            found = found || (Near(g.x, x, 1e-3) && Near(g.y, y, 1e-3));
        }
        if (!found) {
            return false;
        }
    }
    return true;
}

bool SyncFingers(AndroidTouchBackend& backend, const std::vector<P>& want) {
    return WaitFor([&] { return MatchesPad(PollOnce(backend), want); }, 1500);
}

// ---------------------------------------------------------------------------
// Pairing code

void TestTokenIsSavedAndReused() {
    ConfigHome config;
    std::string first;
    {
        AndroidTouchBackend backend;
        CHECK(backend.start(0));
        first = backend.token();
        CHECK(IsToken(first));
        CHECK(fs::exists(config.TokenFile()));
        CHECK(Trim(ReadFile(config.TokenFile())) == first);
    }
    {
        // Another launch
        AndroidTouchBackend backend;
        CHECK(backend.start(0));
        CHECK(backend.token() == first);
    }
    {
        // Restarting the listener keeps it too
        AndroidTouchBackend backend;
        CHECK(backend.start(0));
        backend.stop();
        CHECK(backend.start(0));
        CHECK(backend.token() == first);
    }
}

void TestTokenFileIsPrivate() {
    ConfigHome config;
    AndroidTouchBackend backend;
    CHECK(backend.start(0));
    auto perms = fs::status(config.TokenFile()).permissions();
    using fs::perms;
    CHECK((perms & perms::group_all) == perms::none);
    CHECK((perms & perms::others_all) == perms::none);
    CHECK((perms & perms::owner_read) != perms::none);
}

void TestSavedCodeIsUsed() {
    ConfigHome config;
    // As another editor might leave it, with a newline
    WriteFile(config.TokenFile(), "0123abcd\n");
    AndroidTouchBackend backend;
    CHECK(backend.start(0));
    CHECK(backend.token() == "0123abcd");
}

void TestDamagedTokenFileIsReplaced() {
    const char* damaged[] = {"",         "\n",       "garbage", "ABCDEF12",
                             "1234567",  "123456789", "zzzzzzzz", "1234 5678"};
    for (const char* contents : damaged) {
        ConfigHome config;
        WriteFile(config.TokenFile(), contents);
        AndroidTouchBackend backend;
        CHECK(backend.start(0));
        CHECK(IsToken(backend.token()));
        // The file holds the new code, so the next launch agrees
        CHECK(Trim(ReadFile(config.TokenFile())) == backend.token());
    }
}

void TestTokenFallsBackToHomeConfig() {
    ConfigHome config;
    config.xdg().Unset();
    config.home().Set(config.dir().string());
    AndroidTouchBackend backend;
    CHECK(backend.start(0));
    fs::path expected =
        config.dir() / ".config" / "TrackNote" / "phone-pairing-code";
    CHECK(fs::exists(expected));
    CHECK(Trim(ReadFile(expected)) == backend.token());
}

void TestTokenWorksWithoutAHomeFolder() {
    ConfigHome config;
    config.xdg().Unset();
    config.home().Unset();
    AndroidTouchBackend backend;
    CHECK(backend.start(0));
    CHECK(IsToken(backend.token()));
}

void TestUnwritableConfigStillPairs() {
    ConfigHome config;
    // A folder can't be made under a file
    fs::path blocker = config.dir() / "blocker";
    WriteFile(blocker, "x");
    config.xdg().Set((blocker / "sub").string());

    AndroidTouchBackend backend;
    CHECK(backend.start(0));
    CHECK(IsToken(backend.token()));
    Phone phone(backend.port());
    CHECK(phone.Pair(backend.token()));
}

// ---------------------------------------------------------------------------
// Protocol

void TestRightCodePairs() {
    Server server;
    CHECK(!server.backend.connected());
    Phone phone(server.backend.port());
    CHECK(phone.Pair(server.backend.token()));
    // Connected once the phone says how big it is, with its first event
    phone.Event(kDown, 0, {{0, 100, 100}});
    CHECK(WaitFor([&] { return server.backend.connected(); }));
}

void TestWrongCodeIsRejected() {
    Server server;
    std::string wrong = server.backend.token();
    wrong[0] = wrong[0] == 'a' ? 'b' : 'a';
    {
        Phone phone(server.backend.port());
        phone.Send("HELLO " + wrong + "\n");
        CHECK(phone.ReadReply().empty());
        CHECK(phone.WaitClosed());
    }
    CHECK(!server.backend.connected());
    // A wrong guess doesn't lock out the right one
    Phone phone(server.backend.port());
    CHECK(phone.Pair(server.backend.token()));
}

void TestCodeOfWrongLengthIsRejected() {
    Server server;
    for (const std::string& code :
         {server.backend.token() + "0", server.backend.token().substr(1), std::string()}) {
        Phone phone(server.backend.port());
        phone.Send("HELLO " + code + "\n");
        CHECK(phone.ReadReply().empty());
        CHECK(phone.WaitClosed());
    }
}

void TestEventsBeforePairingAreRejected() {
    Server server;
    {
        Phone phone(server.backend.port());
        phone.Event(kDown, 0, {{0, 500, 500}});
        CHECK(phone.WaitClosed());
    }
    CHECK(PollOnce(server.backend).empty());
    CHECK(!server.backend.connected());
}

// Each of these hangs up on the phone and leaves nothing behind
void TestMalformedEventDropsThePhone() {
    const std::vector<std::string> bad = {
        "this is not json\n",
        "{}\n",
        "{\"action\":2,\"width\":1080,\"height\":2400}\n", // no pointers
        "{\"action\":2,\"width\":1080,\"height\":2400,\"pointers\":[{\"id\":0}]}\n",
        Phone::Line(kMove, 0, {{0, 1, 1}}, 0, 2400),     // no width
        Phone::Line(kMove, 0, {{0, 1, 1}}, 1080, -5),    // negative height
        // A finger lifting, without saying which
        "{\"action\":6,\"width\":1080,\"height\":2400,\"pointers\":"
        "[{\"id\":0,\"x\":1,\"y\":1},{\"id\":1,\"x\":2,\"y\":2}]}\n",
    };
    for (const std::string& line : bad) {
        Server server;
        Phone phone(server.backend.port());
        CHECK(phone.Pair(server.backend.token()));
        phone.Send(line);
        CHECK(phone.WaitClosed());
        CHECK(PollOnce(server.backend).empty());
        CHECK(!server.backend.connected());
    }
}

void TestOversizedLineDropsThePhone() {
    Server server;
    Phone phone(server.backend.port());
    CHECK(phone.Pair(server.backend.token()));
    phone.Send(std::string(6000, 'a')); // no newline
    CHECK(phone.WaitClosed());
}

void TestBlankHeartbeatLinesAreIgnored() {
    Server server;
    Phone phone(server.backend.port());
    CHECK(phone.Pair(server.backend.token()));
    phone.Send("\n\n\n");
    phone.Event(kDown, 0, {{0, 540, 1200}});
    CHECK(WaitForFingers(server.backend, 1));
    phone.Send("\n");
    CHECK(WaitForFingers(server.backend, 1));
}

void TestHangingUpClearsFingers() {
    Server server;
    {
        Phone phone(server.backend.port());
        CHECK(phone.Pair(server.backend.token()));
        phone.Event(kDown, 0, {{0, 540, 1200}});
        CHECK(WaitForFingers(server.backend, 1));
        CHECK(server.backend.connected());
        CHECK(server.backend.trackpadInfo().found);
    }
    CHECK(WaitFor([&] { return !server.backend.connected(); }));
    CHECK(PollOnce(server.backend).empty());
    CHECK(!server.backend.trackpadInfo().found);
}

void TestAnotherPhoneCanConnectAfterOne() {
    Server server;
    {
        Phone phone(server.backend.port());
        CHECK(phone.Pair(server.backend.token()));
    }
    Phone phone(server.backend.port());
    CHECK(phone.Pair(server.backend.token()));
    phone.Event(kDown, 0, {{0, 540, 1200}});
    CHECK(WaitForFingers(server.backend, 1));
}

// ---------------------------------------------------------------------------
// Where fingers land

// A phone held upright, with its top edge to the left of the pad
void TestCornersMapToPad() {
    struct Case {
        float x, y;      // phone pixels
        float padX, padY; // 0 to 1, origin top-left
    };
    const Case cases[] = {
        {0, 0, 0, 1},                     // top-left of the phone: pad bottom-left
        {kPhoneWidth, 0, 0, 0},           // top-right: pad top-left
        {0, kPhoneHeight, 1, 1},          // bottom-left: pad bottom-right
        {kPhoneWidth, kPhoneHeight, 1, 0}, // bottom-right: pad top-right
        {kPhoneWidth / 2, kPhoneHeight / 2, 0.5f, 0.5f},
        {kPhoneWidth / 4, kPhoneHeight * 0.75f, 0.75f, 0.75f},
    };
    for (const Case& c : cases) {
        Server server;
        Phone phone(server.backend.port());
        CHECK(phone.Pair(server.backend.token()));
        phone.Event(kDown, 0, {{0, c.x, c.y}});
        std::vector<BrushDetails> fingers;
        CHECK(WaitForFingers(server.backend, 1, &fingers));
        if (fingers.size() == 1) {
            CHECK_NEAR(fingers[0].x, c.padX, 1e-4);
            CHECK_NEAR(fingers[0].y, c.padY, 1e-4);
        }
    }
}

void TestOutOfRangeIsClamped() {
    Server server;
    Phone phone(server.backend.port());
    CHECK(phone.Pair(server.backend.token()));
    phone.Event(kDown, 0, {{0, -50, 3000}});
    std::vector<BrushDetails> fingers;
    CHECK(WaitForFingers(server.backend, 1, &fingers));
    if (fingers.size() == 1) {
        CHECK_NEAR(fingers[0].x, 1.0, 1e-6);
        CHECK_NEAR(fingers[0].y, 1.0, 1e-6);
    }
}

void TestFingersAreOnTheTouchpadSource() {
    Server server;
    Phone phone(server.backend.port());
    CHECK(phone.Pair(server.backend.token()));
    phone.Event(kDown, 0, {{7, 540, 1200}});
    std::vector<BrushDetails> fingers;
    CHECK(WaitForFingers(server.backend, 1, &fingers));
    if (fingers.size() == 1) {
        CHECK(fingers[0].source == BrushSource::Touchpad);
        // Clear of the local trackpad's ids, and not the phone's own
        CHECK(fingers[0].id >= 1000);
    }
}

// The pad is wide when the phone is upright, and its shape is what
// gestures are measured against
void TestPadSizeFollowsThePhone() {
    Server server;
    CHECK(!server.backend.trackpadInfo().found);
    Phone phone(server.backend.port());
    CHECK(phone.Pair(server.backend.token()));
    phone.Event(kDown, 0, {{0, 540, 1200}});
    CHECK(WaitFor([&] { return server.backend.trackpadInfo().found; }));
    TrackpadInfo info = server.backend.trackpadInfo();
    CHECK_NEAR(info.widthMm, kPhoneHeight / 16, 1e-3);
    CHECK_NEAR(info.heightMm, kPhoneWidth / 16, 1e-3);
    CHECK(info.widthMm > info.heightMm);
}

// ---------------------------------------------------------------------------
// Fingers coming and going

void TestSeveralFingersAreTracked() {
    Server server;
    Phone phone(server.backend.port());
    CHECK(phone.Pair(server.backend.token()));
    std::vector<P> both = {{0, 300, 600}, {1, 800, 1800}};
    phone.Event(kDown, 0, {both[0]});
    CHECK(WaitForFingers(server.backend, 1));
    phone.Event(kPointerDown, 1, both);
    std::vector<BrushDetails> fingers;
    CHECK(WaitForFingers(server.backend, 2, &fingers));
    CHECK(MatchesPad(fingers, both));
    if (fingers.size() == 2) {
        CHECK(fingers[0].id != fingers[1].id);
    }
    // Moving
    both[0].x += 100;
    both[1].y -= 200;
    phone.Event(kMove, 0, both);
    CHECK(SyncFingers(server.backend, both));
}

void TestPointerUpRemovesOnlyThatFinger() {
    Server server;
    Phone phone(server.backend.port());
    CHECK(phone.Pair(server.backend.token()));
    std::vector<P> both = {{0, 300, 600}, {1, 800, 1800}};
    phone.Event(kDown, 0, {both[0]});
    phone.Event(kPointerDown, 1, both);
    CHECK(WaitForFingers(server.backend, 2));
    // The event still lists the finger that is lifting
    phone.Event(kPointerUp, 0, both);
    CHECK(SyncFingers(server.backend, {both[1]}));
    phone.Event(kPointerDown, 1, both); // the first finger goes down again
    CHECK(WaitForFingers(server.backend, 2));
}

void TestUpAndCancelRemoveEverything() {
    for (int action : {kUp, kCancel}) {
        Server server;
        Phone phone(server.backend.port());
        CHECK(phone.Pair(server.backend.token()));
        std::vector<P> both = {{0, 300, 600}, {1, 800, 1800}};
        phone.Event(kDown, 0, {both[0]});
        phone.Event(kPointerDown, 1, both);
        CHECK(WaitForFingers(server.backend, 2));
        phone.Event(action, 0, both);
        CHECK(WaitForFingers(server.backend, 0));
    }
}

// Android hands its ids out again, but each touch is its own finger here
void TestReusedPhoneIdGetsANewFinger() {
    Server server;
    Phone phone(server.backend.port());
    CHECK(phone.Pair(server.backend.token()));
    phone.Event(kDown, 0, {{0, 540, 1200}});
    std::vector<BrushDetails> first;
    CHECK(WaitForFingers(server.backend, 1, &first));
    phone.Event(kUp, 0, {{0, 540, 1200}});
    CHECK(WaitForFingers(server.backend, 0));
    phone.Event(kDown, 0, {{0, 540, 1200}});
    std::vector<BrushDetails> second;
    CHECK(WaitForFingers(server.backend, 1, &second));
    if (first.size() == 1 && second.size() == 1) {
        CHECK(first[0].id != second[0].id);
    }
}

// A touch that is over before the app looks is still reported once
void TestQuickTapIsNotLost() {
    Server server;
    Phone phone(server.backend.port());
    CHECK(phone.Pair(server.backend.token()));
    const P tap = {0, 200, 400};
    const P after = {5, 900, 2000};
    // The last event says the phone is a little wider. That shows up in the
    // pad's size without polling, so the fingers can be left alone until
    // all three events are applied
    const float widerWidth = 1100;
    phone.Event(kDown, 0, {tap});
    phone.Event(kUp, 0, {tap});
    phone.Event(kDown, 0, {after}, widerWidth, kPhoneHeight);
    CHECK(WaitFor([&] {
        return Near(server.backend.trackpadInfo().heightMm, widerWidth / 16, 1e-3);
    }));

    // The tap was never looked at, so it's reported this once
    std::vector<BrushDetails> first = PollOnce(server.backend);
    CHECK(first.size() == 2);
    auto [tapX, tapY] = PadOf(tap);
    auto [afterX, afterY] = PadOf(after, widerWidth, kPhoneHeight);
    int tapId = -1;
    int afterId = -2;
    for (const BrushDetails& d : first) {
        if (Near(d.x, tapX, 1e-3) && Near(d.y, tapY, 1e-3)) {
            tapId = d.id;
        }
        if (Near(d.x, afterX, 1e-3) && Near(d.y, afterY, 1e-3)) {
            afterId = d.id;
        }
    }
    CHECK(tapId >= 1000);
    CHECK(afterId >= 1000);
    CHECK(tapId != afterId);

    // And never again
    std::vector<BrushDetails> second = PollOnce(server.backend);
    CHECK(second.size() == 1);
    if (second.size() == 1) {
        CHECK(second[0].id == afterId);
    }
}

// A touch that was looked at while it was down goes as soon as it lifts
void TestSeenTouchGoesWhenLifted() {
    Server server;
    Phone phone(server.backend.port());
    CHECK(phone.Pair(server.backend.token()));
    phone.Event(kDown, 0, {{0, 200, 400}});
    CHECK(WaitForFingers(server.backend, 1));
    phone.Event(kUp, 0, {{0, 200, 400}});
    CHECK(WaitForFingers(server.backend, 0));
    CHECK(PollOnce(server.backend).empty());
}

void TestHoverDoesNotAddFingers() {
    Server server;
    Phone phone(server.backend.port());
    CHECK(phone.Pair(server.backend.token()));
    phone.Event(kHoverMove, 0, {{3, 100, 100}});
    phone.Event(kDown, 0, {{0, 540, 1200}}); // applied after the hover
    std::vector<BrushDetails> fingers;
    CHECK(WaitForFingers(server.backend, 1, &fingers));
    CHECK(MatchesPad(fingers, {{0, 540, 1200}}));
}

void TestRepeatedPhoneIdCountsOnce() {
    Server server;
    Phone phone(server.backend.port());
    CHECK(phone.Pair(server.backend.token()));
    phone.Event(kDown, 0, {{0, 300, 600}, {0, 800, 1800}});
    std::vector<BrushDetails> fingers;
    CHECK(WaitForFingers(server.backend, 1, &fingers));
    CHECK(MatchesPad(fingers, {{0, 300, 600}}));
}

void TestDisablingStopsFingers() {
    Server server;
    Phone phone(server.backend.port());
    CHECK(phone.Pair(server.backend.token()));
    phone.Event(kDown, 0, {{0, 540, 1200}});
    CHECK(WaitForFingers(server.backend, 1));
    CHECK(server.backend.trackpadInfo().found);

    server.backend.setEnabled(false);
    CHECK(PollOnce(server.backend).empty());
    CHECK(!server.backend.trackpadInfo().found);

    server.backend.setEnabled(true);
    CHECK(WaitForFingers(server.backend, 1));
    CHECK(server.backend.trackpadInfo().found);
}

// ---------------------------------------------------------------------------
// Gestures, through InputManager

// Like the laptop pad: found, with its size unknown, and no fingers down
class UnknownSizePad : public InputBackend {
  public:
    void poll(const InputContext&, std::vector<BrushDetails>&) override {}
    TrackpadInfo trackpadInfo() const override { return {true, 0.0f, 0.0f}; }
};

struct Totals {
    double dx = 0;
    double dy = 0;
    double scale = 1;
    double rotation = 0;
    int swipe = 0;
    int touchDowns = 0; // strokes the pad started
};

struct Rig {
    ConfigHome config;
    InputManager input;
    AndroidTouchBackend* backend = nullptr;
    std::unique_ptr<Phone> phone;
    InputContext ctx;
    double time = 100.0;
    Totals totals;
    bool failed = false; // the phone's fingers didn't arrive where they should

    // Relative mode, where fingers only make gestures
    explicit Rig(bool laptopPad = false) {
        ctx.canvasWidth = 1000;
        ctx.canvasHeight = 700;
        ctx.touchpadDraws = false;
        if (laptopPad) {
            input.addBackend(std::make_unique<UnknownSizePad>());
        }
        auto owned = std::make_unique<AndroidTouchBackend>();
        CHECK(owned->start(0));
        backend = owned.get();
        input.addBackend(std::move(owned));
        phone = std::make_unique<Phone>(backend->port());
        CHECK(phone->Pair(backend->token()));
    }

    void Frame() {
        time += 1.0 / 60.0;
        glfwSetTime(time);
        input.update(ctx, false);
        const ViewDelta& d = input.viewDelta();
        totals.dx += d.dx;
        totals.dy += d.dy;
        totals.scale *= d.scale;
        totals.rotation += d.rotation;
        totals.swipe += d.pageSwipe;
        for (const BrushEvent& e : input.events()) {
            if (e.source == BrushSource::Touchpad && e.phase == BrushPhase::Down) {
                totals.touchDowns++;
            }
        }
    }

    void Frames(int n) {
        for (int i = 0; i < n; i++) {
            Frame();
        }
    }

    static std::vector<P> Lerp(const std::vector<P>& a, const std::vector<P>& b,
                               float t) {
        std::vector<P> out;
        for (size_t i = 0; i < a.size(); i++) {
            out.push_back({a[i].id, a[i].x + (b[i].x - a[i].x) * t,
                           a[i].y + (b[i].y - a[i].y) * t});
        }
        return out;
    }

    // Waits for the backend to hold exactly these fingers. Once one wait
    // fails the rest are skipped, so a broken mapping fails fast instead of
    // waiting out every frame
    bool Sync(const std::vector<P>& want) {
        if (failed) {
            return false;
        }
        if (!SyncFingers(*backend, want)) {
            CHECK(!"the phone's fingers never reached the backend as expected");
            failed = true;
        }
        return !failed;
    }

    // Puts the fingers down at `from`, moves them to `to` over `steps`
    // frames, and lifts them one at a time, like the app would send it
    Totals Perform(const std::vector<P>& from, const std::vector<P>& to,
                   int steps = 30) {
        totals = Totals();
        const size_t n = from.size();

        std::vector<P> down = {from[0]};
        phone->Event(kDown, 0, down);
        if (!Sync(down)) {
            return totals;
        }
        Frames(4);
        for (size_t i = 1; i < n; i++) {
            down.assign(from.begin(), from.begin() + static_cast<long>(i) + 1);
            phone->Event(kPointerDown, static_cast<int>(i), down);
            if (!Sync(down)) {
                return totals;
            }
            Frames(3);
        }
        Frames(6);

        for (int s = 1; s <= steps; s++) {
            std::vector<P> now = Lerp(from, to, static_cast<float>(s) / steps);
            phone->Event(kMove, 0, now);
            if (!Sync(now)) {
                return totals;
            }
            Frame();
        }
        Frames(6);

        for (size_t i = n - 1; i >= 1; i--) {
            std::vector<P> listed(to.begin(), to.begin() + static_cast<long>(i) + 1);
            std::vector<P> left(to.begin(), to.begin() + static_cast<long>(i));
            phone->Event(kPointerUp, static_cast<int>(i), listed);
            if (!Sync(left)) {
                return totals;
            }
            Frames(2);
        }
        phone->Event(kUp, 0, {to[0]});
        CHECK(WaitForFingers(*backend, 0));
        Frames(10);
        return totals;
    }
};

const float kCx = kPhoneWidth / 2;
const float kCy = kPhoneHeight / 2;
const float kR = 150.0f;
const float kRoot = 0.70710678f;

// Two fingers side by side across the phone's x axis
std::vector<P> TwoFingers(float half) {
    return {{0, kCx - half, kCy}, {1, kCx + half, kCy}};
}

void TestPinchOutZoomsIn() {
    Rig rig;
    Totals t = rig.Perform(TwoFingers(kR), TwoFingers(2 * kR));
    CHECK(t.scale > 1.5);
    CHECK(t.scale < 2.5);
    CHECK_NEAR(t.rotation, 0.0, 0.05);
}

void TestPinchInZoomsOut() {
    Rig rig;
    Totals t = rig.Perform(TwoFingers(2 * kR), TwoFingers(kR));
    CHECK(t.scale < 0.7);
    CHECK(t.scale > 0.4);
}

// The phone's x axis is the pad's y, flipped: right on the phone is up the pad
void TestPanAlongPhoneXMovesPadUp() {
    Rig rig;
    std::vector<P> from = TwoFingers(kR);
    std::vector<P> to = {{0, from[0].x + 300, kCy}, {1, from[1].x + 300, kCy}};
    Totals t = rig.Perform(from, to);
    CHECK(t.dy < -100);
    CHECK(std::abs(t.dx) < 5);
    CHECK_NEAR(t.scale, 1.0, 0.01);
}

// The phone's y axis is the pad's x axis: down the phone is right on the pad
void TestPanAlongPhoneYMovesPadRight() {
    Rig rig;
    std::vector<P> from = TwoFingers(kR);
    std::vector<P> to = {{0, from[0].x, kCy + 400}, {1, from[1].x, kCy + 400}};
    Totals t = rig.Perform(from, to);
    CHECK(t.dx > 100);
    CHECK(std::abs(t.dy) < 5);
}

// A twist that looks clockwise on the phone is clockwise on the pad. Swapping
// the axes without flipping one mirrors the pad, which reverses it
void TestTwistKeepsItsDirection() {
    Rig clockwise;
    Totals cw = clockwise.Perform(
        TwoFingers(kR), {{0, kCx - kR * kRoot, kCy - kR * kRoot},
                         {1, kCx + kR * kRoot, kCy + kR * kRoot}});
    CHECK(cw.rotation > 0.5);
    CHECK(cw.rotation < 1.0);
    CHECK_NEAR(cw.scale, 1.0, 0.01);

    Rig counter;
    Totals ccw = counter.Perform(
        TwoFingers(kR), {{0, kCx - kR * kRoot, kCy + kR * kRoot},
                         {1, kCx + kR * kRoot, kCy - kR * kRoot}});
    CHECK(ccw.rotation < -0.5);
    CHECK(ccw.rotation > -1.0);
}

// The laptop pad is found but its size is unknown. That must not give the
// phone's fingers the wrong shape, which squashed every gesture
void TestLaptopPadDoesNotDistortGestures() {
    const std::vector<P> to = {{0, kCx - kR * kRoot, kCy - kR * kRoot},
                               {1, kCx + kR * kRoot, kCy + kR * kRoot}};
    Rig alone;
    Totals without = alone.Perform(TwoFingers(kR), to);
    Rig beside(true);
    Totals with = beside.Perform(TwoFingers(kR), to);

    CHECK(with.rotation > 0.5);
    CHECK_NEAR(with.rotation, without.rotation, 0.05);

    Rig aloneZoom;
    Rig besideZoom(true);
    Totals a = aloneZoom.Perform(TwoFingers(kR), TwoFingers(2 * kR));
    Totals b = besideZoom.Perform(TwoFingers(kR), TwoFingers(2 * kR));
    CHECK_NEAR(a.scale, b.scale, 0.05);
}

void TestThreeFingerFlickTurnsPages() {
    const float y = kCy + 300;
    const float top = kCy - 300;
    std::vector<P> low = {{0, kCx - 200, y}, {1, kCx, y}, {2, kCx + 200, y}};
    std::vector<P> high = {{0, kCx - 200, top}, {1, kCx, top}, {2, kCx + 200, top}};

    Rig rig;
    // Up the phone is left on the pad, which is the next page
    Totals up = rig.Perform(low, high, 8);
    CHECK(up.swipe == 1);
    CHECK_NEAR(up.scale, 1.0, 0.01);
    CHECK_NEAR(up.rotation, 0.0, 0.01);

    rig.time += 2.0; // past the lockout after a page turn
    Totals down = rig.Perform(high, low, 8);
    CHECK(down.swipe == -1);
}

void TestSlowThreeFingerDragDoesNotTurnPages() {
    Rig rig;
    const float y = kCy + 300;
    const float top = kCy - 300;
    Totals t = rig.Perform({{0, kCx - 200, y}, {1, kCx, y}, {2, kCx + 200, y}},
                           {{0, kCx - 200, top}, {1, kCx, top}, {2, kCx + 200, top}},
                           240);
    CHECK(t.swipe == 0);
}

void TestOneFingerMakesNoGesture() {
    Rig rig;
    Totals t = rig.Perform({{0, kCx, kCy}}, {{0, kCx + 300, kCy + 600}});
    CHECK_NEAR(t.dx, 0.0, 1e-9);
    CHECK_NEAR(t.dy, 0.0, 1e-9);
    CHECK_NEAR(t.scale, 1.0, 1e-9);
    CHECK_NEAR(t.rotation, 0.0, 1e-9);
    CHECK(t.swipe == 0);
    // Relative mode: the phone doesn't draw, only the OS cursor does
    CHECK(t.touchDowns == 0);
}

// Absolute mode: fingers draw, so they aren't gestures
void TestAbsoluteModeDrawsInsteadOfGesturing() {
    Rig rig;
    rig.ctx.touchpadDraws = true;
    Totals t = rig.Perform(TwoFingers(kR), TwoFingers(2 * kR));
    CHECK_NEAR(t.scale, 1.0, 1e-9);
    CHECK_NEAR(t.dx, 0.0, 1e-9);
    CHECK_NEAR(t.dy, 0.0, 1e-9);
    CHECK_NEAR(t.rotation, 0.0, 1e-9);
    CHECK(t.touchDowns >= 1);
}

} // namespace

int main() {
    // No window is needed, only glfwGetTime, so the null platform keeps
    // this running without a display
    glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_NULL);
    if (!glfwInit()) {
        std::fprintf(stderr, "MobileInputTests: glfwInit failed\n");
        return 1;
    }

    TestTokenIsSavedAndReused();
    TestTokenFileIsPrivate();
    TestSavedCodeIsUsed();
    TestDamagedTokenFileIsReplaced();
    TestTokenFallsBackToHomeConfig();
    TestTokenWorksWithoutAHomeFolder();
    TestUnwritableConfigStillPairs();

    TestRightCodePairs();
    TestWrongCodeIsRejected();
    TestCodeOfWrongLengthIsRejected();
    TestEventsBeforePairingAreRejected();
    TestMalformedEventDropsThePhone();
    TestOversizedLineDropsThePhone();
    TestBlankHeartbeatLinesAreIgnored();
    TestHangingUpClearsFingers();
    TestAnotherPhoneCanConnectAfterOne();

    TestCornersMapToPad();
    TestOutOfRangeIsClamped();
    TestFingersAreOnTheTouchpadSource();
    TestPadSizeFollowsThePhone();

    TestSeveralFingersAreTracked();
    TestPointerUpRemovesOnlyThatFinger();
    TestUpAndCancelRemoveEverything();
    TestReusedPhoneIdGetsANewFinger();
    TestQuickTapIsNotLost();
    TestSeenTouchGoesWhenLifted();
    TestHoverDoesNotAddFingers();
    TestRepeatedPhoneIdCountsOnce();
    TestDisablingStopsFingers();

    TestPinchOutZoomsIn();
    TestPinchInZoomsOut();
    TestPanAlongPhoneXMovesPadUp();
    TestPanAlongPhoneYMovesPadRight();
    TestTwistKeepsItsDirection();
    TestLaptopPadDoesNotDistortGestures();
    TestThreeFingerFlickTurnsPages();
    TestSlowThreeFingerDragDoesNotTurnPages();
    TestOneFingerMakesNoGesture();
    TestAbsoluteModeDrawsInsteadOfGesturing();

    glfwTerminate();
    return CheckResult("MobileInputTests");
}
