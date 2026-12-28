#!/usr/bin/env sh
# The game, as the editor builds it: build_export.sh [<platform>-<debug|release>]
set -eu

ROOT="$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd)"
TARGET="${1:-macos-debug}"
"$(dirname -- "$0")/configure_export.sh" "$TARGET"

case "$TARGET" in
    *-release) CONFIG=Release ;;
    *) CONFIG=Debug ;;
esac
# A game for a device gets its profile from Apple as Xcode would.
case "$TARGET" in
    ios-device-*) set -- -- -allowProvisioningUpdates ;;
    *) set -- ;;
esac
cmake --build "$ROOT/Export/build/$TARGET" --config "$CONFIG" -j "$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 8)" "$@"
