#!/usr/bin/env sh
set -eu

# The read-only mirrors of the libraries that are useful on their own (context/infrastructure.md,
# "Mirrors"): toyship-studio/<Folder> holds the history of one folder of this repository.
#
#     sh scripts/mirrors.sh build [Library ...]
#     MIRROR_TOKEN=<token> sh scripts/mirrors.sh publish [Library ...]
#
# Without names a command takes every library of the list below.
#
# build — each folder alone, the way its mirror is built: it is copied out of the tree, so a build
# that reaches for anything of the engine around it fails, and configured as a top-level project,
# with its examples and smoke tests; the smoke tests that need no display are run. A neighbour
# library is not fetched from its mirror: the copy of the same commit takes its place
# (FETCHCONTENT_SOURCE_DIR_<NAME>), so the build says what the mirrors will hold once this commit
# is published, not what they hold now. Every library is tried; the command fails if one did.
#   PANDA_MIRROR_WORK_DIR — where the copies and the build trees go (a folder of the temporary one).
#   PANDA_BUILD_PARALLEL — the jobs of a build (4).
#
# publish — the history of every folder is split out with git subtree and pushed to main of its
# mirror. All of them go from one commit, the one checked out, so the mains of the mirrors fit
# each other: a library fetches its neighbours at main (PANDA_MIRROR_REF). Nothing is pushed
# unless every mirror takes a push of this token. The push is forced: the engine history may be
# rewritten, and the mirrors follow it. Needs the whole history (a checkout with fetch-depth 0).

# The libraries that have a mirror, a library after the ones it fetches. A library joins the list
# when its repository exists.
MIRROR_LIBRARIES="PandaAsync Rain Fern Miren PandaUI"
MIRROR_ORGANIZATION="toyship-studio"

ROOT="$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)"

usage() {
    echo "usage: sh scripts/mirrors.sh build|publish [Library ...]" >&2
    exit 2
}

# A path the cmake of this system takes: the shell of Git for Windows says /d/folder, cmake does not.
native_path() {
    (cd "$1" && { pwd -W 2>/dev/null || pwd; })
}

# A line that opens or closes a folded part of a GitHub Actions log.
log_group() {
    if [ -n "${GITHUB_ACTIONS:-}" ]; then echo "::group::$1"; else echo "== $1"; fi
}
log_group_end() {
    if [ -n "${GITHUB_ACTIONS:-}" ]; then echo "::endgroup::"; fi
}

summary() {
    echo "$1"
    if [ -n "${GITHUB_STEP_SUMMARY:-}" ]; then echo "$1" >> "$GITHUB_STEP_SUMMARY"; fi
}

# MARK: - build

# A program of a build tree: where the generator has one configuration, and where it keeps every
# one in a folder of its own (Visual Studio).
built_program() {
    for candidate in "$1/$2" "$1/$2.exe" "$(dirname "$1/$2")/Release/$(basename "$2").exe"; do
        if [ -f "$candidate" ]; then
            echo "$candidate"
            return 0
        fi
    done
    echo "not built: $2" >&2
    return 1
}

run_smoke() {
    program="$(built_program "$1" "$2")" || return 1
    echo "-- $2"
    "$program" || return 1
}

build_library() {
    library="$1"
    source_dir="$MIRROR_SOURCES/$library"
    build_dir="$MIRROR_BUILDS/$library"
    # The neighbours of the same commit, for whoever fetches them.
    set --
    for neighbour in $MIRROR_LIBRARIES; do
        if [ "$neighbour" != "$library" ]; then
            name="$(echo "$neighbour" | tr '[:lower:]' '[:upper:]')"
            set -- "$@" "-DFETCHCONTENT_SOURCE_DIR_$name=$MIRROR_SOURCES/$neighbour"
        fi
    done
    # PandaUI alone leaves its backend on Fern and Miren out (it fetches both): here it is asked
    # for, so the backend is built outside the engine too.
    if [ "$library" = "PandaUI" ]; then set -- "$@" -DPANDAUI_BUILD_FERN_MIREN=ON; fi
    cmake -S "$source_dir" -B "$build_dir" -DCMAKE_BUILD_TYPE=Release --no-warn-unused-cli "$@" || return 1
    cmake --build "$build_dir" --config Release --parallel "${PANDA_BUILD_PARALLEL:-4}" || return 1
    # The smoke tests a machine without a display runs.
    case "$library" in
        PandaAsync) run_smoke "$build_dir" Smoke/PandaAsyncSmoke || return 1 ;;
        Rain) run_smoke "$build_dir" Smoke/RainSmoke || return 1 ;;
        Fern) run_smoke "$build_dir" FernFilesSmoke || return 1 ;;
        PandaUI)
            run_smoke "$build_dir" Smoke/PandaUISolverSmoke || return 1
            run_smoke "$build_dir" Smoke/PandaUISmoke || return 1
            ;;
    esac
}

mirrors_build() {
    work="${PANDA_MIRROR_WORK_DIR:-${RUNNER_TEMP:-${TMPDIR:-/tmp}}/panda-mirrors}"
    mkdir -p "$work"
    work="$(native_path "$work")"
    MIRROR_SOURCES="$work/src"
    MIRROR_BUILDS="$work/build"
    rm -rf "$MIRROR_SOURCES" "$MIRROR_BUILDS"
    mkdir -p "$MIRROR_SOURCES" "$MIRROR_BUILDS"
    # Every library of the list is copied: one that is not built now is a neighbour of one that is.
    for library in $MIRROR_LIBRARIES; do
        cp -R "$ROOT/$library" "$MIRROR_SOURCES/$library"
    done

    failed=""
    for library in "$@"; do
        log_group "$library alone"
        if build_library "$library"; then
            result="built"
        else
            result="FAILED"
            failed="$failed $library"
        fi
        log_group_end
        summary "- $library: $result"
    done
    if [ -n "$failed" ]; then
        echo "These folders do not build alone:$failed" >&2
        return 1
    fi
}

# MARK: - publish

mirror_url() {
    echo "https://x-access-token:${MIRROR_TOKEN}@github.com/$MIRROR_ORGANIZATION/$1.git"
}

mirrors_publish() {
    if [ -z "${MIRROR_TOKEN:-}" ]; then
        if [ -n "${GITHUB_ACTIONS:-}" ]; then
            echo "::warning::Neither PANDA_MIRRORS_TOKEN nor PANDA_BUILDS_TOKEN is set: the mirrors were built but not published"
            return 0
        fi
        echo "MIRROR_TOKEN is not set" >&2
        return 1
    fi
    cd "$ROOT"

    # The history of each folder, as a commit of its own line (quiet: the progress of a split is
    # a line per commit of the engine, and what follows is what the log is read for).
    for library in "$@"; do
        commit="$(git subtree split --quiet --prefix="$library")"
        eval "commit_$library=\$commit"
    done

    # Every mirror has to take a push of this token before one of them is given anything. Each
    # answer is a line of the log: a mirror that is not named among the refusals took the push.
    refused=""
    for library in "$@"; do
        eval "commit=\$commit_$library"
        if answer="$(git push --dry-run --force "$(mirror_url "$library")" "$commit:refs/heads/main" 2>&1)"; then
            echo "- $library: the token may push"
        else
            refused="$refused $library"
            echo "- $library: REFUSED"
            # What git said, without the token it may repeat.
            echo "$answer" | sed "s|$MIRROR_TOKEN|***|g" >&2
        fi
    done
    if [ -n "$refused" ]; then
        summary "Nothing is published: the token may not push to$refused."
        echo "Every mirror is a repository $MIRROR_ORGANIZATION/<Folder> the token may write to (Contents: Read and write)." >&2
        echo "A fine-grained token lists its repositories, and one created after the token is not among them until it is added there: \"denied to <user>\" with error 403 is that — GitHub knows the token and its owner, the repository is not on its list." >&2
        return 1
    fi

    for library in "$@"; do
        eval "commit=\$commit_$library"
        git push --force "$(mirror_url "$library")" "$commit:refs/heads/main"
        summary "- Published https://github.com/$MIRROR_ORGANIZATION/$library at $(git rev-parse --short "$commit")"
    done
    summary "- All from $(git rev-parse --short HEAD) of the engine"
}

# MARK: - the command

[ $# -ge 1 ] || usage
command="$1"
shift
if [ $# -eq 0 ]; then
    # shellcheck disable=SC2086
    set -- $MIRROR_LIBRARIES
fi
for library in "$@"; do
    case " $MIRROR_LIBRARIES " in
        *" $library "*) ;;
        *)
            echo "No mirror is listed for '$library'. The list: $MIRROR_LIBRARIES" >&2
            exit 2
            ;;
    esac
done

case "$command" in
    build) mirrors_build "$@" ;;
    publish) mirrors_publish "$@" ;;
    *) usage ;;
esac
