// A watch over a folder, and a file written whole or not at all.
//
//     FernWatchExample [folder]
//
// The folder (the current one by default) is watched with everything under it by what the system
// has — FSEvents, ReadDirectoryChangesW, inotify. Nothing is called back: the changes wait in the
// watcher until the loop takes them. Every five seconds the example writes a file of its own into
// the folder with Fern::writeFileAtomically, so there is something to see. Ctrl+C ends it.

#include <Fern/Files/AtomicWrite.hpp>
#include <Fern/Files/FileWatcher.hpp>

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <string>
#include <thread>

int main(int argc, char **argv) {
    std::error_code error;
    const std::filesystem::path folder = std::filesystem::weakly_canonical(argc > 1 ? argv[1] : ".", error);
    if (error || !std::filesystem::is_directory(folder, error)) {
        std::fprintf(stderr, "%s is not a folder\n", argc > 1 ? argv[1] : ".");
        return 1;
    }
    Fern::FileWatcher watcher({folder});
    std::printf("Watching %s\n", folder.string().c_str());

    const std::filesystem::path note = folder / "fern-watch-example.txt";
    int beat = 0;
    for (int tick = 0;; ++tick) {
        if (tick % 50 == 0) {
            // The file is never seen half written: the bytes go beside it and take its place in
            // one step.
            std::string why;
            if (!Fern::writeFileAtomically(note, "beat " + std::to_string(++beat) + "\n", &why)) {
                std::fprintf(stderr, "%s was not written: %s\n", note.string().c_str(), why.c_str());
            }
        }
        Fern::FileWatcher::Changes changes;
        if (watcher.take(changes)) {
            if (changes.everything) { std::printf("too much changed at once: read the folder again\n"); }
            for (const std::filesystem::path &path : changes.paths) {
                // What happened to a path is not said: it is looked at as it is now.
                std::printf("%s %s\n", std::filesystem::exists(path, error) ? "changed" : "gone   ", path.string().c_str());
            }
            std::fflush(stdout);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
}
