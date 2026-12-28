#pragma once

#include <Panda/Assets/Base/Path.hpp>

#include <atomic>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

namespace Panda {

// A build as its steps see it: what they say goes here, and a stop is asked for here. The steps
// run one after another on a worker (ProjectBuilds), the lines are taken on the main thread.
class BuildRun final {
public:
    std::atomic<bool> cancelRequested{false};

    void say(std::string line); // a line of the output
    std::vector<std::string> takeLines();

private:
    std::mutex m_mutex;
    std::vector<std::string> m_lines;
};

// false ends the build as failed.
using BuildStep = std::function<bool(BuildRun &)>;

// The steps every builder has.
namespace BuildSteps {

    // Runs a program and passes on what it says. It is stopped at its next line of output.
    BuildStep command(path_t executable, std::vector<std::string> arguments);
    // Deletes a folder; why it has to go is said first.
    BuildStep removeFolder(path_t folder, std::string why = {});
    // A file or a folder in place of what `to` was.
    BuildStep copy(path_t from, path_t to);
    // Opens a project in its IDE.
    BuildStep open(path_t project);
    // What a build cannot begin without is missing: the build fails with that.
    BuildStep failure(std::string reason);

} // namespace BuildSteps

} // namespace Panda
