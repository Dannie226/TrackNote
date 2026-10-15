#pragma once

#include "input/InputManager.h"

#include <map>
#include <mutex>

/*
 * Touchpad contacts on macOS from Apple's private MultitouchSupport
 * framework. Like the other touchpad backends, contacts come out as 0 to
 * 1 across the pad, (0, 0) at the top-left
 */
class MacTouchpadBackend : public InputBackend {
  public:
    // Nothing is reported while enabled is false, so the trackpad can
    // still move the cursor to click buttons
    explicit MacTouchpadBackend(const bool& enabled);
    ~MacTouchpadBackend() override;

    void poll(const InputContext& ctx, std::vector<BrushDetails>& out) override;
    TrackpadInfo trackpadInfo() const override { return info; }

    struct Contact {
        float x; // 0 to 1 across the pad, left to right
        float y; // 0 to 1 down the pad, top to bottom
    };

    // Called on the framework's thread with every finger on the pad
    void SetContacts(std::map<int, Contact> next);

  private:
    const bool& enabled;
    void* device = nullptr;
    TrackpadInfo info;
    std::mutex mutex;
    std::map<int, Contact> contacts;
};
