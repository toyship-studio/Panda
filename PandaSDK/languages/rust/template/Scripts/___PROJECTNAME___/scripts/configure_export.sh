#!/usr/bin/env sh
# The project of the game in Export/build, as the editor makes it: configure_export.sh [<platform>-<debug|release>]
# The data of the game is cooked by the editor first (Export Game).
set -eu

ROOT="$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd)"
TARGET="${1:-macos-debug}"
if [ ! -e "$ROOT/.Panda/sdk" ]; then
    echo "No link to the PandaSDK: open the project in PandaEditor once, or ln -s <PandaSDK> .Panda/sdk"
    exit 1
fi

case "$TARGET" in
    macos-*) set -- -G Xcode ;;
    ios-simulator-*)
        set -- -G Xcode -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_SYSROOT=iphonesimulator -DCMAKE_OSX_ARCHITECTURES=arm64 ;;
    ios-device-*)
        set -- -G Xcode -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_SYSROOT=iphoneos -DCMAKE_OSX_ARCHITECTURES=arm64 ;;
    windows-*) set -- -A x64 ;;
    linux-debug) set -- -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Debug ;;
    linux-release) set -- -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release ;;
    *) echo "Unknown target: $TARGET (macos, ios-simulator, ios-device, windows or linux, -debug or -release)"; exit 1 ;;
esac
cmake -S "$ROOT/Export" -B "$ROOT/Export/build/$TARGET" "$@"
