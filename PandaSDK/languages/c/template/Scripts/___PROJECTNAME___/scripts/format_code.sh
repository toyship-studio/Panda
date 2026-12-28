#!/usr/bin/env sh
# The sources of the scripts, laid out by .clang-format.
set -eu

SOURCES="$(CDPATH= cd -- "$(dirname -- "$0")/../src" && pwd)"
if ! command -v clang-format > /dev/null; then
    echo "clang-format is not installed"
    exit 1
fi
find "$SOURCES" -type f \( -name '*.c' -o -name '*.cpp' -o -name '*.h' -o -name '*.hpp' \) -exec clang-format -i {} +
