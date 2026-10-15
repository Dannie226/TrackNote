// Windows absolute tracking.
// Touches come from the Precision Touchpad's raw HID reports (see windows_touchpad/), read on a
// worker thread through a hidden message-only window. The cursor is moved with SendInput, and a
// low-level mouse hook drops the touchpad's own relative movement while a finger is being tracked.
#include "abstrack/tracking/Mapping.hpp"
#include "abstrack/tracking/Tracking.hpp"
#include "abstrack/tracking/windows_touchpad/WindowsTouchpadReader.hpp"

#include <algorithm>
#include <atomic>
#include <climits>
#include <cmath>
#include <future>
#include <mutex>
#include <thread>

namespace {

constexpr ULONG_PTR ourEventMarker = 0x54524B50; // tags the cursor moves we send ourselves
constexpr UINT msgSettingsChanged  = WM_APP + 1;
const wchar_t* const windowClassName = L"AbsTrackTouchpadListener";

const char* const noTouchpadProblem = "No precision touchpad found.";
const char* const listenProblem     = "Couldn't listen to the touchpad. Restart the app.";
const char* const hookProblem =
    "Couldn't block the touchpad's own cursor movement, so the cursor may jump while tracking.";

class WindowsTrackingBackend : public TrackingBackend {
  public:
    WindowsTrackingBackend();
    ~WindowsTrackingBackend() override;

    TrackpadInfo GetTrackpadInfo() override { return trackpad; }
    void ApplySettings(const TrackingSettings& newSettings) override;
    bool GetFingerPosition(float& x, float& y) override;
    const char* GetProblem() override { return problem; }

    // Worker thread
    LRESULT OnMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT OnMouseHook(int code, WPARAM wParam, LPARAM lParam);

  private:
    void Run(std::promise<bool>& ready);
    void OnTouchFrame();
    void UpdateHook();
    void MoveCursor(const ScreenPoint& point);
    void SetButton(bool down); // holds the left button for touch-to-draw

    WindowsTouchpadReader reader; // only used on the worker thread after it starts
    TrackpadInfo trackpad;
    std::atomic<const char*> problem{ nullptr };

    std::mutex mutex; // guards settings and the finger position
    TrackingSettings settings;
    bool  fingerDown = false;
    float fingerX = 0.0f;
    float fingerY = 0.0f;

    // Worker thread state
    std::thread worker;
    HWND window = nullptr;
    HHOOK mouseHook = nullptr;
    int trackedFinger = -1;
    POINT lastCursor = { LONG_MIN, LONG_MIN };
    bool buttonHeld = false;
    std::atomic<bool> blockTrackpadMovement{ false };
    std::atomic<bool> blockTrackpadButtons{ false }; // while we hold the button, so a tap can't end the stroke
};

// Low-level hooks have no user pointer, so the hook reaches the backend through this
std::atomic<WindowsTrackingBackend*> activeBackend{ nullptr };

LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    if (msg == WM_NCCREATE)
    {
        auto create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    }
    auto backend = reinterpret_cast<WindowsTrackingBackend*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (backend)
        return backend->OnMessage(hwnd, msg, wParam, lParam);
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT CALLBACK MouseHookProc(int code, WPARAM wParam, LPARAM lParam)
{
    if (WindowsTrackingBackend* backend = activeBackend)
        return backend->OnMouseHook(code, wParam, lParam);
    return CallNextHookEx(nullptr, code, wParam, lParam);
}

WindowsTrackingBackend::WindowsTrackingBackend()
{
    float widthMm = 0.0f, heightMm = 0.0f;
    if (!reader.FindTouchpad(widthMm, heightMm))
    {
        problem = noTouchpadProblem;
        return;
    }
    trackpad = { true, widthMm, heightMm };

    activeBackend = this;
    std::promise<bool> ready;
    std::future<bool> started = ready.get_future();
    worker = std::thread([this, &ready] { Run(ready); });
    if (!started.get())
        problem = listenProblem;
}

WindowsTrackingBackend::~WindowsTrackingBackend()
{
    if (worker.joinable())
    {
        if (window)
            PostMessageW(window, WM_CLOSE, 0, 0);
        worker.join();
    }
    activeBackend = nullptr;
}

void WindowsTrackingBackend::Run(std::promise<bool>& ready)
{
    HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW windowClass{};
    windowClass.cbSize        = sizeof(windowClass);
    windowClass.lpfnWndProc   = WindowProc;
    windowClass.hInstance     = instance;
    windowClass.lpszClassName = windowClassName;
    RegisterClassExW(&windowClass); // fails harmlessly if already registered

    window = CreateWindowExW(0, windowClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, instance, this);
    if (!window || !reader.Register(window))
    {
        if (window)
            DestroyWindow(window);
        window = nullptr;
        ready.set_value(false);
        return;
    }
    ready.set_value(true); // ready is gone after this, the constructor stops waiting

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
}

LRESULT WindowsTrackingBackend::OnMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg)
    {
    case WM_INPUT:
        if (reader.HandleRawInput(reinterpret_cast<HRAWINPUT>(lParam)))
            OnTouchFrame();
        break; // DefWindowProc still has to clean up the input
    case msgSettingsChanged:
        UpdateHook();
        return 0;
    case WM_DESTROY:
        SetButton(false);
        blockTrackpadMovement = false;
        if (mouseHook)
        {
            UnhookWindowsHookEx(mouseHook);
            mouseHook = nullptr;
        }
        reader.Unregister();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void WindowsTrackingBackend::ApplySettings(const TrackingSettings& newSettings)
{
    {
        std::lock_guard<std::mutex> lock(mutex);
        settings = newSettings;
    }
    if (window)
        PostMessageW(window, msgSettingsChanged, 0, 0);
}

bool WindowsTrackingBackend::GetFingerPosition(float& x, float& y)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (!fingerDown)
        return false;
    x = fingerX;
    y = fingerY;
    return true;
}

// The hook only runs while tracking is on, so it isn't slowing down every mouse move otherwise
void WindowsTrackingBackend::UpdateHook()
{
    bool enabled, requirePress;
    {
        std::lock_guard<std::mutex> lock(mutex);
        enabled      = settings.enabled;
        requirePress = settings.requirePress;
    }

    // Let go straight away if tracking or touch-to-draw was switched off mid-stroke
    if (!enabled || requirePress)
        SetButton(false);

    if (enabled && !mouseHook)
    {
        mouseHook = SetWindowsHookExW(WH_MOUSE_LL, MouseHookProc, GetModuleHandleW(nullptr), 0);
        if (!mouseHook)
            problem = hookProblem;
        else if (problem == hookProblem)
            problem = nullptr;
    }
    else if (!enabled && mouseHook)
    {
        blockTrackpadMovement = false;
        UnhookWindowsHookEx(mouseHook);
        mouseHook = nullptr;
    }
}

void WindowsTrackingBackend::OnTouchFrame()
{
    // Keep following the same finger while it stays down, otherwise take the lowest contact ID
    const auto& contacts = reader.GetContacts();
    const TouchpadContact* finger = nullptr;
    auto tracked = contacts.find(trackedFinger);
    if (tracked != contacts.end())
        finger = &tracked->second;
    else if (!contacts.empty())
        finger = &contacts.begin()->second;
    trackedFinger = finger ? finger->id : -1;

    TrackingSettings current;
    {
        std::lock_guard<std::mutex> lock(mutex);
        fingerDown = finger != nullptr;
        if (finger)
        {
            fingerX = finger->x;
            fingerY = finger->y;
        }
        current = settings;
    }

    const bool tracking = finger && current.enabled;
    blockTrackpadMovement = tracking && mouseHook;
    if (tracking)
    {
        const float padWidth  = trackpad.widthMm  > 0.0f ? trackpad.widthMm  : 1.0f;
        const float padHeight = trackpad.heightMm > 0.0f ? trackpad.heightMm : 1.0f;
        MoveCursor(MapFingerToScreen(current, finger->x, finger->y, padWidth, padHeight));
        SetButton(!current.requirePress); // after the move, so the stroke starts where the finger is
    }
    else
    {
        SetButton(false);
        lastCursor = { LONG_MIN, LONG_MIN };
    }
}

void WindowsTrackingBackend::SetButton(bool down)
{
    if (down == buttonHeld)
        return;
    buttonHeld = down;
    blockTrackpadButtons = down && mouseHook;

    INPUT input{};
    input.type           = INPUT_MOUSE;
    input.mi.dwFlags     = down ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP;
    input.mi.dwExtraInfo = ourEventMarker;
    SendInput(1, &input, sizeof(input));
}

void WindowsTrackingBackend::MoveCursor(const ScreenPoint& point)
{
    const POINT pixel = { std::lround(point.x), std::lround(point.y) };
    if (pixel.x == lastCursor.x && pixel.y == lastCursor.y)
        return;
    lastCursor = pixel;

    // Absolute SendInput coordinates go from 0 to 65535 across the whole virtual desktop.
    // Physical pixels, since GLFW makes the process per-monitor DPI aware.
    const int left   = GetSystemMetrics(SM_XVIRTUALSCREEN);
    const int top    = GetSystemMetrics(SM_YVIRTUALSCREEN);
    const int width  = std::max(GetSystemMetrics(SM_CXVIRTUALSCREEN) - 1, 1);
    const int height = std::max(GetSystemMetrics(SM_CYVIRTUALSCREEN) - 1, 1);

    INPUT input{};
    input.type           = INPUT_MOUSE;
    input.mi.dx          = std::lround((pixel.x - left) * 65535.0 / width);
    input.mi.dy          = std::lround((pixel.y - top) * 65535.0 / height);
    input.mi.dwFlags     = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK;
    input.mi.dwExtraInfo = ourEventMarker;
    SendInput(1, &input, sizeof(input));
}

LRESULT WindowsTrackingBackend::OnMouseHook(int code, WPARAM wParam, LPARAM lParam)
{
    if (code == HC_ACTION)
    {
        auto info = reinterpret_cast<const MSLLHOOKSTRUCT*>(lParam);
        const bool ours = info->dwExtraInfo == ourEventMarker;
        if (!ours && wParam == WM_MOUSEMOVE && blockTrackpadMovement)
            return 1; // block relative tracking
        if (!ours && (wParam == WM_LBUTTONDOWN || wParam == WM_LBUTTONUP) && blockTrackpadButtons)
            return 1; // a tap or click would end the touch-to-draw stroke
    }
    return CallNextHookEx(nullptr, code, wParam, lParam);
}

} // namespace

std::unique_ptr<TrackingBackend> CreateTrackingBackend()
{
    return std::make_unique<WindowsTrackingBackend>();
}
