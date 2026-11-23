#pragma once

#include "../input/InputManager.h"

#include <sys/types.h>

#include <mutex>
#include <thread>

#include <pthread.h>

class Subprocess {
public:
    Subprocess(const char* program);
    Subprocess(const Subprocess& other) = delete;
    Subprocess(Subprocess&& other) = delete;
    ~Subprocess();

    Subprocess& operator=(const Subprocess& other) = delete;
    Subprocess& operator=(Subprocess&& other) = delete;

    void Read(void* buf, size_t count);
    void Write(void* buf, size_t count);

    void Close();

private:
    int program_output;
    int program_input;
};

class LinuxDrawingBackend : public InputBackend {
public:
    LinuxDrawingBackend();
    ~LinuxDrawingBackend() override;

    virtual void poll(const InputContext& ctx,
                      std::vector<BrushDetails>& out) override;
    TrackpadInfo trackpadInfo() const override;
    // Stops the pad moving the system cursor, on X11 and Wayland alike: the
    // helper takes the input devices exclusively (EVIOCGRAB), so the
    // compositor no longer receives their events
    void setSystemCursorOff(bool off) override;

private:
    struct ProcessInfo {
        std::mutex mut;
        std::vector<BrushDetails> contacts;
        int32_t x_min;
        int32_t x_max;
        int32_t y_min;
        int32_t y_max;
    };

    friend void poll_input(std::shared_ptr<ProcessInfo> i,
                           std::shared_ptr<Subprocess> p);

    std::shared_ptr<Subprocess> poll_process;
    std::shared_ptr<ProcessInfo> i;
    std::thread thread;

    // GUI thread only. What the helper was last told to do, so a request
    // that doesn't change anything costs nothing
    bool cursorOff = false;
};
