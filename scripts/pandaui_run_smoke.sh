#!/usr/bin/env sh
set -eu

ROOT="$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)"
PARALLEL="${PANDA_BUILD_PARALLEL:-8}"
BUILD_DIR="${PANDA_BUILD_DIR:-$ROOT/cmake-build-debug}"

# Smoke tests of PandaUI (PandaUI/Smoke): the solver of the layout by conditions built by itself, and the layouts on a tree of views. No window and no GPU is needed.
cmake --build "$BUILD_DIR" --target PandaUISolverSmoke PandaUISmoke --parallel "$PARALLEL"
"$BUILD_DIR/PandaUI/Smoke/PandaUISolverSmoke"
exec "$BUILD_DIR/PandaUI/Smoke/PandaUISmoke"
