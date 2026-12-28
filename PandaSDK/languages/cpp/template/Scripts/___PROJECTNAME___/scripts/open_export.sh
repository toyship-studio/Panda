#!/usr/bin/env sh
# The project of the game in its IDE, Xcode or Visual Studio: open_export.sh [<platform>-<debug|release>]
set -eu

ROOT="$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd)"
TARGET="${1:-macos-debug}"
"$(dirname -- "$0")/configure_export.sh" "$TARGET"

for PROJECT in "$ROOT/Export/build/$TARGET"/*.xcodeproj "$ROOT/Export/build/$TARGET"/*.sln*; do
    [ -e "$PROJECT" ] || continue
    case "$PROJECT" in
        *.xcodeproj) open "$PROJECT" ;;
        *) cmd.exe //C start "" "$(cygpath -w "$PROJECT")" ;;
    esac
    exit 0
done
echo "No project of an IDE in $ROOT/Export/build/$TARGET"
exit 1
