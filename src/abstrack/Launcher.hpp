#pragma once

#include <string>

/*
 * Starts the absolute tracking app (the AbsTrackGui target, built along
 * with TrackNote). It runs as its own process: it reads the touchpad and
 * moves the cursor for every app, and Windows only lets one window per
 * process receive the touchpad's raw input, which TrackNote already uses.
 * The app keeps running after TrackNote exits
 */
class TrackingAppLauncher {
  public:
    TrackingAppLauncher() = default;
    TrackingAppLauncher(const TrackingAppLauncher&) = delete;
    TrackingAppLauncher& operator=(const TrackingAppLauncher&) = delete;
    ~TrackingAppLauncher();

    /*
     * Starts the app, or brings it to the front if it's still running.
     * Returns false and sets Message() if it couldn't be started
     */
    bool Open();

    bool IsRunning();

    // Why the last Open failed, empty if it didn't
    const std::string& Message() const { return message; }

  private:
#ifdef _WIN32
    void* process = nullptr; // HANDLE
#else
    int pid = 0;
#endif
    std::string message;
};
