#include "./LinuxDrawingBackend.hpp"

#include <climits>
#include <iostream>
#include <linux/prctl.h>
#include <mutex>
#include <stdexcept>
#include <string>
#include <sys/prctl.h>

#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <unistd.h>

Subprocess::Subprocess(const char* program) {
    int out_fds[2] = {0};
    int in_fds[2] = {0};

    pipe(out_fds);
    pipe(in_fds);

    pid_t pid = fork();

    if (pid == 0) {
        dup2(out_fds[0], STDIN_FILENO);
        dup2(in_fds[1], STDOUT_FILENO);

        prctl(PR_SET_PDEATHSIG, SIGKILL);

        close(out_fds[1]);
        close(in_fds[0]);

        const char* name = std::strrchr(program, '/');

        if (name == NULL) {
            name = program;
        }

        execlp(program, name, (char*)NULL);
        exit(-1);
    }

    close(out_fds[0]);
    close(in_fds[1]);

    program_input = out_fds[1];
    program_output = in_fds[0];
}

Subprocess::~Subprocess() { Close(); }

void Subprocess::Read(void* buf, size_t count) {
    if (program_output == 0) {
        return;
    }

    while (count > 0) {
        ssize_t ret = read(program_output, buf, count);

        if (ret < 0) {
            if (errno == EINTR) {
                continue;
            }
            throw std::runtime_error("Failed to read input from program");
        }
        if (ret == 0) {
            throw std::runtime_error("the linux_poll helper exited");
        }

        count -= ret;
        buf = (((char*)buf) + ret);
    }
}

void Subprocess::Write(void* buf, size_t count) {
    if (program_input == 0) {
        return;
    }
    while (count > 0) {
        ssize_t ret = write(program_input, buf, count);

        if (ret < 0) {
            throw std::runtime_error("Failed to write output to program");
        }

        count -= ret;
        buf = (((char*)buf) + ret);
    }
}

void Subprocess::Close() {
    if (program_input != 0) {
        close(program_input);
    }

    if (program_output != 0) {
        close(program_output);
    }
}

enum stdin_action : uint8_t {
    Scan = 0,
    List = 1,
    SetDevice = 2,
    GetDevice = 3,
    GetDeviceProps = 4,
    GetDeviceBounds = 5,
    TouchUpdate = 6,
    SetGrab = 7,
};

void poll_input(std::shared_ptr<LinuxDrawingBackend::ProcessInfo> i,
                std::shared_ptr<Subprocess> p) {

    try {
        while (true) {
            uint8_t err = 0;
            p->Read(&err, 1);

            if (err) {
                uint64_t errLen = 0;
                p->Read(&errLen, 8);

                std::unique_ptr<char[]> e(new char[errLen + 1]);
                p->Read(e.get(), errLen);

                e[errLen] = '\0';

                std::cerr << "Got an error: " << e.get() << std::endl;
                continue;
            }

            stdin_action a;

            p->Read(&a, 1);

            switch (a) {
            case Scan: {
                uint64_t numDevices = 0;

                p->Read(&numDevices, 8);

                uint64_t nameLen = 0;
                int32_t numSlots = 0;
                std::unique_ptr<char[]> e;

                for (uint64_t i = 0; i < numDevices; i++) {
                    p->Read(&nameLen, 8);

                    e = std::move(
                        std::unique_ptr<char[]>(new char[nameLen + 1]));
                    e[nameLen] = '\0';

                    p->Read(e.get(), nameLen);
                    p->Read(&numSlots, 4);

                    std::cout << "Name: " << e.get() << ", Slots: " << numSlots
                              << std::endl;
                }

                // A new list means the old device is gone (or this is the
                // first scan): drop its contacts and size, so a stroke on it
                // ends and nothing is mapped with its bounds. The bounds of
                // the new device follow
                {
                    std::scoped_lock<std::mutex> l(i->mut);
                    for (auto& c : i->contacts) {
                        c.id = -1;
                    }
                    i->x_min = i->x_max = 0;
                    i->y_min = i->y_max = 0;
                }
                break;
            }

            case List: {
                uint64_t numDevices = 0;

                p->Read(&numDevices, 8);

                uint64_t nameLen = 0;
                int32_t numSlots = 0;
                std::unique_ptr<char[]> e;

                for (uint64_t i = 0; i < numDevices; i++) {
                    p->Read(&nameLen, 8);

                    e = std::move(
                        std::unique_ptr<char[]>(new char[nameLen + 1]));
                    e[nameLen] = '\0';

                    p->Read(e.get(), nameLen);
                    p->Read(&numSlots, 4);

                    std::cout << "Name: " << e.get() << ", Slots: " << numSlots
                              << std::endl;
                }
                break;
            }
            case SetDevice: {
                std::cout << "Set device" << std::endl;
                break;
            }
            case GetDevice: {
                uint64_t selectedDevice = 0;

                p->Read(&selectedDevice, 8);

                std::cout << "Selected device: " << selectedDevice << std::endl;
                break;
            }

            case GetDeviceProps: {
                uint64_t props = 0;

                p->Read(&props, 8);

                std::cout << "Props: " << props << std::endl;
                break;
            }

            case GetDeviceBounds: {
                int32_t slotCount = 0;
                int32_t x_min = 0;
                int32_t x_max = 0;
                int32_t y_min = 0;
                int32_t y_max = 0;

                p->Read(&slotCount, 4);
                p->Read(&x_min, 4);
                p->Read(&x_max, 4);
                p->Read(&y_min, 4);
                p->Read(&y_max, 4);

                i->mut.lock();

                i->contacts.resize(slotCount);

                for (int32_t j = 0; j < slotCount; j++) {
                    i->contacts[j].id = -1;
                }

                i->x_max = x_max;
                i->x_min = x_min;
                i->y_max = y_max;
                i->y_min = y_min;

                i->mut.unlock();
                std::cout << "Got bounds" << std::endl;

                break;
            }

            case SetGrab: {
                break;
            }

            case TouchUpdate: {
                uint64_t numUpdated = 0;
                p->Read(&numUpdated, 8);

                int32_t slot = 0;
                int32_t trackingId = 0;
                int32_t x = 0;
                int32_t y = 0;

                std::scoped_lock<std::mutex> l(i->mut);

                for (uint64_t j = 0; j < numUpdated; j++) {
                    p->Read(&slot, 4);
                    p->Read(&trackingId, 4);
                    p->Read(&x, 4);
                    p->Read(&y, 4);

                    i->contacts[slot].id = trackingId;
                    i->contacts[slot].x = x;
                    i->contacts[slot].y = y;
                }
            }
            }
        }
    } catch (const std::exception& e) {
        std::cerr << "Touchpad input stopped: " << e.what()
                  << ". Check the messages above, and that linux_poll is "
                     "setgid input (sudo chown :input build/linux_poll && "
                     "sudo chmod g+s build/linux_poll)"
                  << std::endl;
    }
}

// The helper is built next to the app. The working directory can be anywhere
// (an IDE usually runs from the build folder), so it isn't used first
static std::string FindHelper() {
    char exe[PATH_MAX] = {};
    ssize_t length = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
    if (length > 0) {
        std::string path(exe, static_cast<size_t>(length));
        path = path.substr(0, path.rfind('/') + 1) + "linux_poll";
        if (access(path.c_str(), X_OK) == 0) {
            return path;
        }
    }
    if (access("./build/linux_poll", X_OK) == 0) {
        return "./build/linux_poll";
    }
    return "";
}

LinuxDrawingBackend::LinuxDrawingBackend()
    : i(std::make_shared<ProcessInfo>()) {
    // Writing to a helper that has exited must fail, not kill the app
    signal(SIGPIPE, SIG_IGN);

    std::string helper = FindHelper();
    if (helper.empty()) {
        std::cerr << "linux_poll helper not found next to the app or in "
                     "./build, so the touchpad is unavailable. Build the "
                     "whole project to create it."
                  << std::endl;
        return;
    }

    poll_process = std::make_shared<Subprocess>(helper.c_str());
    thread = std::thread(poll_input, i, poll_process);

    char commands[] = {
        Scan, SetDevice,       0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, GetDeviceBounds,
    };

    try {
        poll_process->Write(commands, sizeof(commands));
    } catch (const std::exception& e) {
        std::cerr << "Could not talk to linux_poll: " << e.what() << std::endl;
    }
}

LinuxDrawingBackend::~LinuxDrawingBackend() {
    if (poll_process) {
        poll_process->Close();
    }
    if (thread.joinable()) {
        thread.detach();
    }
}

void LinuxDrawingBackend::poll(const InputContext& ctx,
                               std::vector<BrushDetails>& out) {
    std::scoped_lock<std::mutex> s(i->mut);

    float x_range = i->x_max - i->x_min;
    float y_range = i->y_max - i->y_min;

    for (auto& d : i->contacts) {
        if (d.id != -1) {
            out.push_back({BrushSource::Touchpad, d.id,
                           (d.x - i->x_min) / x_range,
                           (d.y - i->y_min) / y_range});
        }
    }
}

void LinuxDrawingBackend::setSystemCursorOff(bool off) {
    if (off == cursorOff || !poll_process) {
        return;
    }
    cursorOff = off;

    char command[] = {SetGrab, static_cast<char>(off ? 1 : 0)};
    try {
        poll_process->Write(command, sizeof(command));
    } catch (const std::exception& e) {
        std::cerr << "Could not talk to linux_poll: " << e.what() << std::endl;
    }
}

// The helper doesn't send the pad's resolution, so its size in mm is unknown
TrackpadInfo LinuxDrawingBackend::trackpadInfo() const {
    std::scoped_lock<std::mutex> s(i->mut);
    TrackpadInfo info;
    info.found = i->x_max > i->x_min && i->y_max > i->y_min;
    return info;
}
