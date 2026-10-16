# Installing TrackNote on macOS

Requires macOS 11 (Big Sur) or newer, on an Apple Silicon or Intel Mac.

## Install from the .dmg

1. Download `TrackNote-<version>-macOS.dmg` from [Releases](https://github.com/Dannie226/TrackNote/releases).
2. Open the .dmg and drag **TrackNote** onto **Applications**.
3. Open TrackNote from Applications.

The app isn't signed with an Apple Developer ID, so macOS blocks the first launch:

- **macOS 15 or newer:** click **Done**, then go to **System Settings > Privacy & Security** and click **Open Anyway**.
- **macOS 11 to 14:** Control-click TrackNote in Applications and choose **Open**.

## Build from source

Requires the Xcode Command Line Tools and CMake 3.20 or newer:

```sh
xcode-select --install
brew install cmake
```

Build the app and copy it into Applications:

```sh
git clone https://github.com/Dannie226/TrackNote.git
cd TrackNote
cmake -S . -B build-macos -DCMAKE_BUILD_TYPE=Release
cmake --build build-macos --config Release
cp -R build-macos/TrackNote.app /Applications/
```

To build the .dmg instead, run `sh packaging/macos/package.sh`. It writes
`build-macos/TrackNote-<version>-macOS.dmg`.

Build .dmg from source, .dmg 

```sh
sh packaging/macos/package.sh
```
see more in [packaging/macos](../packaging/macos/README.md)

## Absolute tracking

The first time you turn on absolute tracking, allow it in **System Settings >
Privacy & Security** under both **Accessibility** and **Input Monitoring**.

## Uninstall

Drag TrackNote from Applications to the Trash. Your notes stay in your notes folder.
