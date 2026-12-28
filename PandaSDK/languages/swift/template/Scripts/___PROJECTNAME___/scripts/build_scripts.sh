#!/usr/bin/env sh
# The library of the scripts, as the editor builds it: build_scripts.sh [debug|release]
set -eu

ROOT="$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd)"
CONFIG="${1:-debug}"
if [ ! -e "$ROOT/.Panda/sdk" ]; then
    echo "No link to the PandaSDK: open the project in PandaEditor once, or ln -s <PandaSDK> .Panda/sdk"
    exit 1
fi

swift_build() {
    swift build --package-path "$ROOT" -c "$CONFIG" --product ScriptLibrary "$@"
}
MADE="$(swift_build --show-bin-path)"
# Linked anew: swift does not know when a library of the PandaSDK changed.
rm -f "$MADE/libScriptLibrary.dylib" "$MADE/libScriptLibrary.so" "$MADE/ScriptLibrary.dll"
swift_build

# Next to the library: what the packages of the project bring to run.
BIN="$ROOT/Scripts/___PROJECTNAME___/bin"
mkdir -p "$BIN"
for FILE in "$MADE"/*.bundle "$MADE"/*.resources "$MADE"/*.framework "$MADE"/*.dylib "$MADE"/*.so "$MADE"/*.dll; do
    [ -e "$FILE" ] || continue
    NAME="$(basename "$FILE" | sed "s/ScriptLibrary/___PROJECTNAME___/")"
    rm -rf "$BIN/$NAME"
    cp -R "$FILE" "$BIN/$NAME"
done
