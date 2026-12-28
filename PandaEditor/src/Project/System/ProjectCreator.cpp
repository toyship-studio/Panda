#include "ProjectCreator.hpp"
#include "PandaSdkLocator.hpp"
#include "ProjectLanguages.hpp"

#include <Fern/Files/AtomicWrite.hpp>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>

namespace Panda {

namespace {

    // What stands in the names and in the texts of a template for what a project has of its own.
    using Replacements = std::vector<std::pair<std::string, std::string>>;

    std::string replaced(std::string text, const Replacements &replacements) {
        for (const auto &[from, to] : replacements) {
            for (size_t at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size())) {
                text.replace(at, from.size(), to);
            }
        }
        return text;
    }

    // The identifier of an application of Apple: letters, digits, hyphens and dots.
    std::string bundleIdentifierOf(const std::string &projectName) {
        std::string identifier = "com.company." + projectName;
        for (char &c : identifier) {
            const bool allowed = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.';
            if (!allowed) { c = '-'; }
        }
        return identifier;
    }

    // The files of a template as new files of the user, whatever the permissions of an installed
    // editor are; a shell script is a program. false — a file could not be written, `problem` says why.
    bool copyTemplate(const path_t &from, const path_t &to, const Replacements &replacements, std::string &problem) {
        using std::filesystem::perms;
        std::error_code error;
        for (const auto &entry : std::filesystem::recursive_directory_iterator(from)) {
            if (!entry.is_regular_file() || entry.path().filename() == ".DS_Store") { continue; }
            const std::string name = std::filesystem::relative(entry.path(), from).generic_string();
            const path_t file = to / path_t(replaced(name, replacements));
            std::ifstream input(entry.path(), std::ios::binary);
            const std::string text{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
            std::filesystem::create_directories(file.parent_path(), error);
            if (!Fern::writeFileAtomically(file, replaced(text, replacements), &problem)) { return false; }
            if (file.extension() == ".sh") {
                const perms program = perms::owner_exec | perms::group_exec | perms::others_exec;
                std::filesystem::permissions(file, program, std::filesystem::perm_options::add, error);
            }
        }
        return true;
    }

} // namespace

bool ProjectCreator::createProject(
    const std::string &name, const path_t &path, const std::string &language, std::string *problem
) {
    const auto fail = [problem](std::string text) {
        if (problem) { *problem = std::move(text); }
        return false;
    };
    const ProjectLanguage *projectLanguage = ProjectLanguages::find(language);
    if (!projectLanguage) {
        return fail(
            ProjectLanguages::all().empty() ? "The editor has no PandaSDK: a project cannot be made."
                                            : "The PandaSDK of this editor is not packaged for the language \"" + language + "\"."
        );
    }
    const path_t commonTemplate = findPandaSdk().value_or(path_t()) / "template";
    const path_t languageTemplate = projectLanguage->folder / "template";
    std::error_code error;
    if (!std::filesystem::is_directory(commonTemplate, error) ||
        !std::filesystem::is_directory(languageTemplate, error)) {
        return fail("The PandaSDK of this editor has no template of a " + projectLanguage->title + " project.");
    }
    std::filesystem::create_directories(path, error);
    if (error) { return fail("The folder of the project could not be made: " + error.message() + "."); }
    const Replacements own = {{"___PROJECTNAME___", name}, {"___BUNDLE_IDENTIFIER___", bundleIdentifierOf(name)}};
    std::string reason;
    if (!copyTemplate(commonTemplate, path, own, reason) || !copyTemplate(languageTemplate, path, own, reason)) {
        return fail("The project could not be made: " + reason + ".");
    }
    return true;
}

} // namespace Panda
