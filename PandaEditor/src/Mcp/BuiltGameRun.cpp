#include "Mcp/BuiltGameRun.hpp"

#include "App/EditorLayer.hpp"
#include "Mcp/Answers.hpp"
#include "Mcp/Picture.hpp"
#include "Project/System/SystemTools.hpp"

#include <Panda/Runtime/CheckRun.hpp>

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <mutex>
#include <thread>

namespace Panda::McpTools {

namespace {

    // The game runs on a thread of its own, the tool asks every frame.
    struct GameRun final {
        std::atomic<bool> done{false};
        bool succeeded = false; // the game left by itself with exit code 0
        std::mutex mutex;
        std::vector<std::string> lines;
        path_t shotFile; // the picture of the last frame, which the game writes
    };

    // The check run is asked for by the environment of the game.
    void play(GameRun &run, const path_t &game, const std::string &frames) {
        const auto collect = [&run](std::string_view line) {
            std::lock_guard<std::mutex> lock(run.mutex);
            run.lines.emplace_back(line);
        };
        const std::string shot = run.shotFile.string();
#if defined(PLATFORM_WINDOWS)
        // The child inherits the environment of the editor: set for the time of the run.
        _putenv_s(CheckRun::FRAMES_VARIABLE, frames.c_str());
        _putenv_s(CheckRun::SHOT_VARIABLE, shot.c_str());
        run.succeeded = SystemTools::runCommand(game, {}, game.parent_path(), collect);
        _putenv_s(CheckRun::FRAMES_VARIABLE, "");
        _putenv_s(CheckRun::SHOT_VARIABLE, "");
#else
        const std::vector<std::string> arguments = {
            std::string(CheckRun::FRAMES_VARIABLE) + "=" + frames,
            std::string(CheckRun::SHOT_VARIABLE) + "=" + shot,
            game.string(),
        };
        run.succeeded = SystemTools::runCommand("/usr/bin/env", arguments, game.parent_path(), collect);
#endif
        run.done = true;
    }

    Mcp::ToolResult runResult(GameRun &run, int frames, size_t limit, uint64_t maxWidth) {
        Mcp::ToolResult result;
        result.isError = !run.succeeded;
        result.text = run.succeeded
                          ? "The game played " + std::to_string(frames) + " frames and left by itself."
                          : "The game did not end well (a crash, its data did not load, or it did not leave in time).";
        CheckShot shot;
        if (shot.read(run.shotFile)) {
            result.png = packPicture(shot.pixels.data(), shot.width, shot.height, shot.bottomUp, maxWidth).png;
            result.text += " Its last frame is the picture (" + std::to_string(shot.width) + "×" +
                           std::to_string(shot.height) + ").";
        } else {
            result.text += " It left no picture of its last frame.";
        }
        std::error_code error;
        std::filesystem::remove(run.shotFile, error);

        std::lock_guard<std::mutex> lock(run.mutex);
        const size_t first = run.lines.size() > limit ? run.lines.size() - limit : 0;
        result.text += first > 0 ? "\nThe last " + std::to_string(limit) + " of " + std::to_string(run.lines.size()) +
                                       " lines of its log:"
                                 : "\nIts log:";
        for (size_t i = first; i < run.lines.size(); ++i) { result.text += "\n" + run.lines[i]; }
        return result;
    }

} // namespace

Mcp::PendingResult runBuiltGame(EditorLayer &editor, const Rain::Value &arguments) {
    const path_t game = editor.builds().builtGame().executable;
    if (game.empty()) {
        return fail(
            "The game is not built for this machine: `export` (cook), then `build` with target `export`. An export "
            "target of another platform (iOS) does not run here."
        );
    }
    const int frames = static_cast<int>(std::clamp(Mcp::numberArgument(arguments, "frames", 120.0), 1.0, 100000.0));
    const size_t limit = static_cast<size_t>(std::clamp(Mcp::numberArgument(arguments, "limit", 40.0), 1.0, 5000.0));
    const uint64_t maxWidth =
        static_cast<uint64_t>(std::clamp(Mcp::numberArgument(arguments, "width", PICTURE_WIDTH), 16.0, 8192.0));
    auto run = std::make_shared<GameRun>();
    std::error_code error;
    const std::string shotName = "panda-check-" + std::to_string(SystemTools::currentProcessId()) + ".shot";
    run->shotFile = std::filesystem::temp_directory_path(error) / shotName;
    std::filesystem::remove(run->shotFile, error);
    std::thread([run, game, frames] { play(*run, game, std::to_string(frames)); }).detach();
    return [run, frames, limit, maxWidth]() -> std::optional<Mcp::ToolResult> {
        if (!run->done) { return std::nullopt; }
        return runResult(*run, frames, limit, maxWidth);
    };
}

} // namespace Panda::McpTools
