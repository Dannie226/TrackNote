#pragma once
#include <atomic>
#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "InputManager.h"

/*
 * Desktop side of the phone touchpad, Linux only for now. Listens for the
 * Android app over TCP and reports its fingers as BrushSource::Touchpad
 * contacts.
 *
 * Protocol, each message one line ending in '\n':
 *   phone:   HELLO <code>
 *   desktop: OK
 *   phone:   one motion event as JSON (see the app's EventSender.cpp), or an
 *            empty line every second so it isn't dropped after 3 seconds
 *
 * The link is not encrypted. The code only keeps out devices that haven't
 * seen it, not someone who can capture traffic on the network
 */
class AndroidTouchBackend : public InputBackend {
public:
    AndroidTouchBackend();
    ~AndroidTouchBackend() override;
    AndroidTouchBackend(const AndroidTouchBackend&) = delete;
    AndroidTouchBackend& operator=(const AndroidTouchBackend&) = delete;

    // Listens on every network interface. Port 0 picks a free one.
    // The code is made once and kept in the user's config folder
    // ($XDG_CONFIG_HOME/TrackNote/phone-pairing-code), so the phone doesn't
    // need re-pairing each launch. Delete that file to get a new code
    bool start(uint16_t port = 5600);
    void stop();

    uint16_t port() const { return port_; }
    const std::string& token() const { return token_; }
    bool connected() const;

    // For the input method dropdown. Disabled, it reports no pad or fingers
    void setEnabled(bool enabled);

    void poll(const InputContext& ctx, std::vector<BrushDetails>& out) override;
    TrackpadInfo trackpadInfo() const override;

private:
    struct Finger {
        int id;  // unique per touch, since Android reuses its ids
        float x;
        float y;
        bool unpolled;
        bool lifted;
    };

    void run();
    void serve(int client);
    bool apply(const std::string& line);
    void disconnect();

    std::thread thread_;
    std::atomic<bool> running_{false};
    int listener_ = -1;
    uint16_t port_ = 0;
    std::string token_;

    mutable std::mutex mutex_;  // everything below
    std::map<int, Finger> fingers_;  // keyed by unique id
    std::map<int, int> active_;      // phone id to unique id
    TrackpadInfo info_;
    bool enabled_ = true;
    int nextId_ = 1000;  // clear of the local trackpad's ids
};
