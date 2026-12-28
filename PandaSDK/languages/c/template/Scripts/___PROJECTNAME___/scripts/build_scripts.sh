#!/usr/bin/env sh
# The library of the scripts, as the editor builds it: build_scripts.sh [debug|release]
set -eu

ROOT="$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd)"
CONFIG="${1:-debug}"
case "$CONFIG" in
    debug) BUILD_TYPE=Debug ;;
    release) BUILD_TYPE=RelWithDebInfo ;;
    *) echo "Unknown configuration: $CONFIG (debug or release)"; exit 1 ;;
esac
if [ ! -e "$ROOT/.Panda/sdk" ]; then
    echo "No link to the PandaSDK: open the project in PandaEditor once, or ln -s <PandaSDK> .Panda/sdk"
    exit 1
fi

SCRIPTS="$ROOT/Scripts/___PROJECTNAME___"
cmake -S "$SCRIPTS" -B "$SCRIPTS/cmake-build-$CONFIG" -DCMAKE_BUILD_TYPE="$BUILD_TYPE" -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build "$SCRIPTS/cmake-build-$CONFIG" --config "$BUILD_TYPE" -j "$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 8)"
