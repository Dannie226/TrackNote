# Tracking backends

`Tracking.hpp` is the contract between the GUI and the per-OS backends. CMake picks one backend:

| OS | File | How it works |
|---|---|---|
| macOS | `MacTrackingBackend.cpp` | MultitouchSupport for fingers, CoreGraphics events for the cursor |
| Linux | `LinuxTrackingBackend.cpp` + `linux_poll/` | setgid helper reads `/dev/input`, uinput virtual pointer moves the cursor |
| Windows | `WindowsTrackingBackend.cpp` + `windows_touchpad/` | Precision Touchpad raw HID reports for fingers, `SendInput` for the cursor, a low-level mouse hook blocks the touchpad's own movement |
| Other | `FakeTrackingBackend.cpp` | stand-in so the GUI still builds |

`Mapping.hpp` holds the finger-to-screen calculation shared by all backends. TrackNote uses it too,
with the canvas as the screen area, for its in-app absolute mode.

## Linux setup (once per machine)

**1. Let the helper read the touchpad.** `linux_poll` reads `/dev/input` so the app itself never needs
access to every input device (see `linux_poll` comments). It must belong to the `input` group with
setgid. After building:

```sh
cmake --build build --target linux_poll_permissions   # asks for sudo
```

Run it again whenever `linux_poll` is rebuilt, since rebuilding resets the permissions.

**2. Let the app move the cursor.** The cursor moves through a virtual device made with `/dev/uinput`.
Give the logged-in user access with a udev rule:

```sh
echo 'KERNEL=="uinput", SUBSYSTEM=="misc", TAG+="uaccess", OPTIONS+="static_node=uinput"' \
    | sudo tee /etc/udev/rules.d/60-tracknote-uinput.rules
sudo udevadm control --reload-rules && sudo udevadm trigger
```

Then log out and back in. Works on both X11 and Wayland.

## macOS setup

Give the app (or the terminal running it) **Input Monitoring** and **Accessibility** in
System Settings > Privacy & Security. The app asks for Accessibility when tracking is first enabled.

## Windows setup

Nothing to set up. It needs a Precision Touchpad (most laptops since 2015); older Synaptics/ELAN
drivers that don't report as one aren't supported. The finger reader in `windows_touchpad/` is
shared with TrackNote's in-app touchpad backend.
