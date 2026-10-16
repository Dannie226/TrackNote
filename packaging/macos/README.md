# macOS installer

On macOS, TrackNote builds as `TrackNote.app`, which holds everything it needs:

```
TrackNote.app/Contents/
  MacOS/TrackNote
  MacOS/AbsTrackGui          the absolute tracking app
  Resources/assets/          fonts
  Frameworks/libpdfium.dylib PDF import, if PDFium is in libraries/
  Info.plist                 from Info.plist.in
```

The code finds these from the running executable (`src/MacBundle`), so the
app works wherever it's installed.

## Making the .dmg

On a Mac, with CMake and the Xcode command line tools:

```sh
sh packaging/macos/package.sh
```

This writes `build-macos/TrackNote-<version>-macOS.dmg`. Opening it shows
TrackNote and an Applications folder to drag it into.

## Releasing an update

1. Raise the version in `project(TrackNote VERSION ...)` in `CMakeLists.txt`
2. Run `sh packaging/macos/package.sh` again

## Signing

The app is signed ad hoc, so it runs on any Mac, but macOS says it can't
check it for malware. People open it the first time by right-clicking it and
choosing Open, or with Open Anyway in System Settings > Privacy & Security.

To skip that, sign with a Developer ID (Apple Developer Program) and notarize:

```sh
codesign --force --deep --options runtime --timestamp \
    -s "Developer ID Application: <name> (<team id>)" build-macos/TrackNote.app
(cd build-macos && cpack -C Release)
xcrun notarytool submit build-macos/TrackNote-<version>-macOS.dmg \
    --keychain-profile <profile> --wait
xcrun stapler staple build-macos/TrackNote-<version>-macOS.dmg
```

Absolute tracking moves the cursor, so the first time it starts, macOS asks
for Accessibility access in System Settings > Privacy & Security.
