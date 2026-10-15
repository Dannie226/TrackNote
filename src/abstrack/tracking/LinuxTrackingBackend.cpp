// Linux absolute tracking.
// Touches come from the linux_poll helper (src/abstrack/tracking/linux_poll), a small setgid "input"
// program that reads /dev/input so this app never needs access to every input device.
// The cursor is moved through a virtual absolute pointer made with uinput, which works on
// both X11 and Wayland.
//
// One-time setup (see README.md in this folder):
//   helper: cmake --build build --target linux_poll_permissions   (asks for sudo)
//   uinput: a udev rule giving the logged-in user access to /dev/uinput
#include "abstrack/tracking/Mapping.hpp"
#include "abstrack/tracking/Tracking.hpp"

#include <fcntl.h>
#include <linux/uinput.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace {

// Actions understood by the helper (see linux_poll/poll.c)
enum HelperAction : uint8_t {
    Scan            = 0,
    SetDevice       = 2,
    GetDeviceProps  = 4,
    GetDeviceBounds = 5,
    TouchUpdate     = 6,
};
constexpr uint8_t  helperOk     = 0;
constexpr uint64_t propPointer  = 2; // indirect pointing device, i.e. a touchpad (see linux_poll/device.h)
constexpr int32_t  uinputMax    = 65535;

const char* const helperMissingProblem =
    "The linux_poll helper wasn't found next to the app. Build the whole project so it's created.";
const char* const helperPermissionProblem =
    "Can't read the touchpad. Give the helper permission once with: "
    "cmake --build build --target linux_poll_permissions";
const char* const noTouchpadProblem = "No touchpad found.";
const char* const helperStoppedProblem = "The touchpad helper stopped. Restart the app.";
const char* const uinputProblem =
    "Can't move the cursor: no access to /dev/uinput. Add the udev rule from "
    "src/abstrack/tracking/README.md, then log out and back in.";

struct Slot {
    int32_t trackingId = -1; // -1 = no finger in this slot
    int32_t x = 0;
    int32_t y = 0;
};

class LinuxTrackingBackend : public TrackingBackend {
  public:
    LinuxTrackingBackend();
    ~LinuxTrackingBackend() override;

    TrackpadInfo GetTrackpadInfo() override { return trackpad; }
    void ApplySettings(const TrackingSettings& newSettings) override;
    bool GetFingerPosition(float& x, float& y) override;
    const char* GetProblem() override;

  private:
    bool StartHelper();
    void StopHelper();
    bool SetUpTouchpad();
    bool OpenVirtualCursor();
    void CloseVirtualCursor();

    // Talking to the helper
    bool Send(uint8_t action);
    bool Send(uint8_t action, uint64_t argument);
    bool ReadBytes(void* data, size_t size);
    template <typename T> bool Read(T& value) { return ReadBytes(&value, sizeof(value)); }
    bool ReadString(std::string& text);
    bool WaitFor(uint8_t action); // reads messages until the reply to `action` arrives
    bool HandleTouchUpdate();
    void ReaderLoop();            // runs on its own thread once the touchpad is set up

    void MoveCursor(ScreenPoint point, const Area& desktop);
    void SetButtonLocked(bool down); // holds the left button for touch-to-draw, needs the mutex

    pid_t helperPid = -1;
    int toHelper   = -1;
    int fromHelper = -1;
    std::thread reader;
    std::atomic<bool> helperStopped{ false };

    TrackpadInfo trackpad;
    int32_t minX = 0, maxX = 1, minY = 0, maxY = 1;
    const char* problem = nullptr; // only touched on the GUI thread

    std::mutex mutex; // guards everything below
    TrackingSettings settings;
    std::vector<Slot> slots;
    int   activeSlot = -1; // the finger that drives the cursor
    bool  fingerDown = false;
    float fingerX = 0.0f;
    float fingerY = 0.0f;
    bool  buttonHeld = false;

    std::atomic<int> uinputFd{ -1 };
};

LinuxTrackingBackend::LinuxTrackingBackend()
{
    // Writing to the helper after it exits must return an error, not kill the app
    signal(SIGPIPE, SIG_IGN);

    if (!StartHelper())
        return;
    if (!SetUpTouchpad())
    {
        StopHelper();
        return;
    }
    reader = std::thread(&LinuxTrackingBackend::ReaderLoop, this);
}

LinuxTrackingBackend::~LinuxTrackingBackend()
{
    StopHelper();
    CloseVirtualCursor();
}

bool LinuxTrackingBackend::StartHelper()
{
    // The helper is built next to the app
    char exePath[PATH_MAX] = {};
    const ssize_t length = readlink("/proc/self/exe", exePath, sizeof(exePath) - 1);
    if (length <= 0)
    {
        problem = helperMissingProblem;
        return false;
    }
    std::string helperPath(exePath, static_cast<size_t>(length));
    helperPath = helperPath.substr(0, helperPath.rfind('/') + 1) + "linux_poll";
    if (access(helperPath.c_str(), X_OK) != 0)
    {
        problem = helperMissingProblem;
        return false;
    }

    int input[2], output[2];
    if (pipe2(input, O_CLOEXEC) != 0)
        return false;
    if (pipe2(output, O_CLOEXEC) != 0)
    {
        close(input[0]);
        close(input[1]);
        return false;
    }

    helperPid = fork();
    if (helperPid == 0)
    {
        // Child: stdin/stdout become the pipes, then run the helper
        dup2(input[0], STDIN_FILENO);
        dup2(output[1], STDOUT_FILENO);
        execl(helperPath.c_str(), "linux_poll", static_cast<char*>(nullptr));
        _exit(127);
    }

    close(input[0]);
    close(output[1]);
    if (helperPid < 0)
    {
        close(input[1]);
        close(output[0]);
        return false;
    }
    toHelper   = input[1];
    fromHelper = output[0];
    return true;
}

void LinuxTrackingBackend::StopHelper()
{
    // Closing its stdin makes the helper exit, which ends the reader thread
    if (toHelper >= 0)
        close(toHelper);
    toHelper = -1;
    if (helperPid > 0)
        kill(helperPid, SIGTERM);
    if (reader.joinable())
        reader.join();
    if (fromHelper >= 0)
        close(fromHelper);
    fromHelper = -1;
    if (helperPid > 0)
        waitpid(helperPid, nullptr, 0);
    helperPid = -1;
}

bool LinuxTrackingBackend::SetUpTouchpad()
{
    if (!Send(Scan) || !WaitFor(Scan))
    {
        problem = helperPermissionProblem;
        return false;
    }

    uint64_t count = 0;
    if (!Read(count))
        return false;
    std::vector<std::string> names(count);
    for (std::string& name : names)
    {
        int32_t slotCount = 0;
        if (!ReadString(name) || !Read(slotCount))
            return false;
    }

    // Pick the first touchpad: the kernel marks them as indirect pointers (touchscreens are direct).
    // Fall back to the name for drivers that don't set the flag.
    uint64_t chosen = 0;
    for (uint64_t i = 1; i <= count && chosen == 0; ++i)
    {
        uint64_t props = 0;
        if (!Send(SetDevice, i) || !WaitFor(SetDevice) || !Send(GetDeviceProps) || !WaitFor(GetDeviceProps) ||
            !Read(props))
            return false;

        std::string lowerName = names[i - 1];
        std::transform(lowerName.begin(), lowerName.end(), lowerName.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if ((props & propPointer) || lowerName.find("touchpad") != std::string::npos)
            chosen = i;
    }
    if (chosen == 0)
    {
        problem = noTouchpadProblem;
        return false;
    }

    int32_t slotCount = 0, resolutionX = 0, resolutionY = 0;
    if (!Send(SetDevice, chosen) || !WaitFor(SetDevice) || !Send(GetDeviceBounds) || !WaitFor(GetDeviceBounds) ||
        !Read(slotCount) || !Read(minX) || !Read(maxX) || !Read(minY) || !Read(maxY) || !Read(resolutionX) ||
        !Read(resolutionY))
        return false;
    if (maxX <= minX || maxY <= minY || slotCount <= 0)
        return false;

    {
        std::lock_guard<std::mutex> lock(mutex);
        slots.assign(static_cast<size_t>(slotCount), Slot{});
    }

    trackpad.found = true;
    if (resolutionX > 0 && resolutionY > 0)
    {
        trackpad.widthMm  = static_cast<float>(maxX - minX) / resolutionX;
        trackpad.heightMm = static_cast<float>(maxY - minY) / resolutionY;
    }
    return true;
}

bool LinuxTrackingBackend::Send(uint8_t action)
{
    return write(toHelper, &action, 1) == 1;
}

bool LinuxTrackingBackend::Send(uint8_t action, uint64_t argument)
{
    uint8_t message[9];
    message[0] = action;
    std::memcpy(message + 1, &argument, sizeof(argument));
    return write(toHelper, message, sizeof(message)) == static_cast<ssize_t>(sizeof(message));
}

bool LinuxTrackingBackend::ReadBytes(void* data, size_t size)
{
    auto* bytes = static_cast<uint8_t*>(data);
    while (size > 0)
    {
        const ssize_t got = read(fromHelper, bytes, size);
        if (got <= 0)
            return false;
        bytes += got;
        size -= static_cast<size_t>(got);
    }
    return true;
}

bool LinuxTrackingBackend::ReadString(std::string& text)
{
    uint64_t length = 0;
    if (!Read(length) || length > 4096)
        return false;
    text.resize(length);
    return length == 0 || ReadBytes(&text[0], length);
}

bool LinuxTrackingBackend::WaitFor(uint8_t action)
{
    while (true)
    {
        uint8_t status = 0, type = 0;
        if (!Read(status))
            return false;
        if (status != helperOk)
        {
            std::string error;
            ReadString(error);
            return false;
        }
        if (!Read(type))
            return false;
        if (type == action)
            return true;
        // Touches can arrive while we wait for a reply
        if (type != TouchUpdate || !HandleTouchUpdate())
            return false;
    }
}

bool LinuxTrackingBackend::HandleTouchUpdate()
{
    uint64_t count = 0;
    if (!Read(count))
        return false;

    std::vector<int32_t> values(count * 4); // slot, tracking id, x, y for each changed slot
    if (count > 0 && !ReadBytes(values.data(), values.size() * sizeof(int32_t)))
        return false;

    TrackingSettings current;
    ScreenPoint point;
    bool moveCursor = false;
    bool holdButton = false;
    {
        std::lock_guard<std::mutex> lock(mutex);
        for (uint64_t i = 0; i < count; ++i)
        {
            const int32_t slot = values[i * 4];
            if (slot >= 0 && static_cast<size_t>(slot) < slots.size())
                slots[slot] = { values[i * 4 + 1], values[i * 4 + 2], values[i * 4 + 3] };
        }

        // Keep following the same finger; when it lifts, switch to any other finger still down
        if (activeSlot < 0 || slots[activeSlot].trackingId < 0)
        {
            activeSlot = -1;
            for (size_t s = 0; s < slots.size(); ++s)
                if (slots[s].trackingId >= 0)
                {
                    activeSlot = static_cast<int>(s);
                    break;
                }
        }

        fingerDown = activeSlot >= 0;
        if (fingerDown)
        {
            const Slot& finger = slots[activeSlot];
            fingerX = std::clamp(static_cast<float>(finger.x - minX) / (maxX - minX), 0.0f, 1.0f);
            fingerY = std::clamp(static_cast<float>(finger.y - minY) / (maxY - minY), 0.0f, 1.0f);

            current = settings;
            if (current.enabled && uinputFd >= 0)
            {
                const float padWidth  = trackpad.widthMm  > 0.0f ? trackpad.widthMm  : 1.0f;
                const float padHeight = trackpad.heightMm > 0.0f ? trackpad.heightMm : 1.0f;
                point = MapFingerToScreen(current, fingerX, fingerY, padWidth, padHeight);
                moveCursor = true;
                holdButton = !current.requirePress;
            }
        }
    }

    if (moveCursor)
        MoveCursor(point, current.desktopArea);

    // After the move, so the stroke starts where the finger is
    std::lock_guard<std::mutex> lock(mutex);
    SetButtonLocked(holdButton);
    return true;
}

void LinuxTrackingBackend::ReaderLoop()
{
    while (true)
    {
        uint8_t status = 0, type = 0;
        if (!Read(status) || status != helperOk || !Read(type) || type != TouchUpdate || !HandleTouchUpdate())
            break;
    }
    helperStopped = true;
    std::lock_guard<std::mutex> lock(mutex);
    fingerDown = false;
}

void LinuxTrackingBackend::ApplySettings(const TrackingSettings& newSettings)
{
    {
        std::lock_guard<std::mutex> lock(mutex);
        settings = newSettings;
        // Let go straight away if tracking or touch-to-draw was switched off mid-stroke
        if (!newSettings.enabled || newSettings.requirePress)
            SetButtonLocked(false);
    }

    // The virtual cursor is only created once tracking is turned on
    if (newSettings.enabled && trackpad.found && uinputFd < 0)
    {
        if (OpenVirtualCursor())
        {
            if (problem == uinputProblem)
                problem = nullptr;
        }
        else
        {
            problem = uinputProblem;
        }
    }
}

bool LinuxTrackingBackend::GetFingerPosition(float& x, float& y)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (!fingerDown)
        return false;
    x = fingerX;
    y = fingerY;
    return true;
}

const char* LinuxTrackingBackend::GetProblem()
{
    if (!problem && helperStopped)
        return helperStoppedProblem;
    return problem;
}

// A virtual "absolute mouse" (like a VM's tablet device): its 0..65535 range covers the whole desktop
bool LinuxTrackingBackend::OpenVirtualCursor()
{
    const int fd = open("/dev/uinput", O_WRONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0)
        return false;

    // A left button (never pressed) makes the system treat it as a pointer instead of a touchscreen
    ioctl(fd, UI_SET_EVBIT, EV_KEY);
    ioctl(fd, UI_SET_KEYBIT, BTN_LEFT);
    ioctl(fd, UI_SET_EVBIT, EV_ABS);
    ioctl(fd, UI_SET_ABSBIT, ABS_X);
    ioctl(fd, UI_SET_ABSBIT, ABS_Y);

    uinput_abs_setup axis = {};
    axis.absinfo.minimum = 0;
    axis.absinfo.maximum = uinputMax;
    axis.code = ABS_X;
    ioctl(fd, UI_ABS_SETUP, &axis);
    axis.code = ABS_Y;
    ioctl(fd, UI_ABS_SETUP, &axis);

    uinput_setup setup = {};
    setup.id.bustype = BUS_VIRTUAL;
    setup.id.vendor  = 0x1209; // pid.codes test vendor
    setup.id.product = 0x0001;
    std::strncpy(setup.name, "TrackNote absolute cursor", UINPUT_MAX_NAME_SIZE - 1);

    if (ioctl(fd, UI_DEV_SETUP, &setup) < 0 || ioctl(fd, UI_DEV_CREATE) < 0)
    {
        close(fd);
        return false;
    }
    uinputFd = fd;
    return true;
}

void LinuxTrackingBackend::CloseVirtualCursor()
{
    {
        std::lock_guard<std::mutex> lock(mutex);
        SetButtonLocked(false);
    }
    const int fd = uinputFd.exchange(-1);
    if (fd < 0)
        return;
    ioctl(fd, UI_DEV_DESTROY);
    close(fd);
}

void LinuxTrackingBackend::MoveCursor(ScreenPoint point, const Area& desktop)
{
    const int fd = uinputFd;
    if (fd < 0 || desktop.width <= 0.0f || desktop.height <= 0.0f)
        return;

    // Desktop coordinates -> the virtual device's 0..65535 range
    const float left = desktop.centerX - desktop.width / 2;
    const float top  = desktop.centerY - desktop.height / 2;
    const float u = std::clamp((point.x - left) / desktop.width, 0.0f, 1.0f);
    const float v = std::clamp((point.y - top) / desktop.height, 0.0f, 1.0f);

    input_event events[3] = {};
    events[0].type  = EV_ABS;
    events[0].code  = ABS_X;
    events[0].value = static_cast<int32_t>(std::lround(u * uinputMax));
    events[1].type  = EV_ABS;
    events[1].code  = ABS_Y;
    events[1].value = static_cast<int32_t>(std::lround(v * uinputMax));
    events[2].type  = EV_SYN;
    events[2].code  = SYN_REPORT;
    if (write(fd, events, sizeof(events)) < 0)
        return; // dropped; the next touch frame tries again
}

void LinuxTrackingBackend::SetButtonLocked(bool down)
{
    const int fd = uinputFd;
    if (down == buttonHeld || fd < 0)
        return;

    input_event events[2] = {};
    events[0].type  = EV_KEY;
    events[0].code  = BTN_LEFT;
    events[0].value = down ? 1 : 0;
    events[1].type  = EV_SYN;
    events[1].code  = SYN_REPORT;
    if (write(fd, events, sizeof(events)) == static_cast<ssize_t>(sizeof(events)))
        buttonHeld = down;
}

} // namespace

std::unique_ptr<TrackingBackend> CreateTrackingBackend()
{
    return std::make_unique<LinuxTrackingBackend>();
}
