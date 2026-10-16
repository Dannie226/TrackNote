#!/bin/sh
# Builds TrackNote.app and the .dmg installer. Run on a Mac from anywhere:
#   sh packaging/macos/package.sh
# The .dmg lands in build-macos/. Raise the version in CMakeLists.txt first
set -e

cd "$(dirname "$0")/../.."

# Intel and Apple Silicon in one app
cmake -S . -B build-macos \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
cmake --build build-macos --config Release
(cd build-macos && cpack -C Release)

echo
ls build-macos/*.dmg
