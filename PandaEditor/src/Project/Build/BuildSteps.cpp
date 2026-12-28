#include "Project/Build/BuildSteps.hpp"

#include "Project/System/SystemTools.hpp"

#include <filesystem>
#include <utility>

namespace Panda {

void BuildRun::say(std::string line) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_lines.push_back(std::move(line));
}

std::vector<std::string> BuildRun::takeLines() {
    std::lock_guard<std::mutex> lock(m_mutex);
    return std::exchange(m_lines, {});
}

BuildStep BuildSteps::command(path_t executable, std::vector<std::string> arguments) {
    return [executable = std::move(executable), arguments = std::move(arguments)](BuildRun &run) {
        std::string line = "> " + executable.filename().string();
        for (const std::string &argument : arguments) { line += " " + argument; }
        run.say(std::move(line));
        const bool done = SystemTools::runCommand(
            executable,
            arguments,
            {},
            [&run](std::string_view text) { run.say(std::string(text)); },
            &run.cancelRequested
        );
        return done && !run.cancelRequested;
    };
}

BuildStep BuildSteps::removeFolder(path_t folder, std::string why) {
    return [folder = std::move(folder), why = std::move(why)](BuildRun &run) {
        if (!why.empty()) { run.say(why); }
        std::error_code error;
        if (!std::filesystem::exists(folder, error)) {
            run.say("Nothing to clean: " + folder.string() + " does not exist.");
            return true;
        }
        run.say("> remove " + folder.string());
        std::filesystem::remove_all(folder, error);
        if (error) { run.say("error: the folder could not be removed: " + error.message()); }
        return !error;
    };
}

BuildStep BuildSteps::copy(path_t from, path_t to) {
    return [from = std::move(from), to = std::move(to)](BuildRun &run) {
        run.say("> copy " + from.filename().string() + " to " + to.string());
        std::error_code error;
        std::filesystem::create_directories(to.parent_path(), error);
        // Under another name first: whoever looks at `to` meanwhile finds it whole or not at all.
        const path_t made = to.parent_path() / ("." + to.filename().string() + ".new");
        std::filesystem::remove_all(made, error);
        const auto options = std::filesystem::copy_options::recursive | std::filesystem::copy_options::copy_symlinks;
        std::filesystem::copy(from, made, options, error);
        if (!error) { std::filesystem::remove_all(to, error); }
        if (!error) { std::filesystem::rename(made, to, error); }
        if (error) { run.say("error: " + from.string() + " could not be copied: " + error.message()); }
        return !error;
    };
}

BuildStep BuildSteps::open(path_t project) {
    return [project = std::move(project)](BuildRun &run) {
        run.say("> open " + project.string());
        const bool opened = SystemTools::openWithDefaultApplication(project);
        if (!opened) { run.say("error: " + project.string() + " could not be opened"); }
        return opened;
    };
}

BuildStep BuildSteps::failure(std::string reason) {
    return [reason = std::move(reason)](BuildRun &run) {
        run.say("error: " + reason);
        return false;
    };
}

} // namespace Panda
