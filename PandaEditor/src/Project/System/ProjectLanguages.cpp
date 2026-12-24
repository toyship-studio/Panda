#include "ProjectLanguages.hpp"

#include "PandaSdkLocator.hpp"
#include "Project/System/JsonFiles.hpp"

#include <Rain/Rain.hpp>

#include <algorithm>
#include <filesystem>

namespace Panda {

namespace {

    // languages/<id>/language.json.
    struct LanguageFile final : public Rain::Codable {
        std::string title;
        std::vector<std::string> extensions;
        std::vector<std::string> buildFiles;
        std::string scriptClass;
        std::string tool;
        std::string toolHint;

        RAIN_FIELDS_BEGIN(LanguageFile)
        RAIN_FIELD(title)
        RAIN_FIELD(extensions)
        RAIN_FIELD(buildFiles)
        RAIN_FIELD(scriptClass)
        RAIN_FIELD(tool)
        RAIN_FIELD(toolHint)
        RAIN_FIELDS_END
    };

    std::vector<ProjectLanguage> readLanguages() {
        std::vector<ProjectLanguage> languages;
        const std::optional<path_t> config = findPandaSdkConfigDirectory(); // <sdk>/lib/cmake/PandaSDK
        if (!config) { return languages; }
        const path_t folder = config->parent_path().parent_path().parent_path() / "languages";
        std::error_code error;
        for (std::filesystem::directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
            LanguageFile file;
            if (!it->is_directory(error) || !readJsonFile(it->path() / "language.json", file)) { continue; }
            ProjectLanguage language;
            language.id = it->path().filename().string();
            language.title = file.title.empty() ? language.id : file.title;
            language.extensions = std::move(file.extensions);
            language.buildFiles = std::move(file.buildFiles);
            language.scriptClass = std::move(file.scriptClass);
            language.tool = std::move(file.tool);
            language.toolHint = std::move(file.toolHint);
            language.folder = it->path();
            languages.push_back(std::move(language));
        }
        std::sort(languages.begin(), languages.end(), [](const ProjectLanguage &left, const ProjectLanguage &right) {
            const bool leftDefault = left.id == ProjectLanguages::DEFAULT;
            const bool rightDefault = right.id == ProjectLanguages::DEFAULT;
            return leftDefault != rightDefault ? leftDefault : left.title < right.title;
        });
        return languages;
    }

} // namespace

const std::vector<ProjectLanguage> &ProjectLanguages::all() {
    static const std::vector<ProjectLanguage> s_languages = readLanguages();
    return s_languages;
}

const ProjectLanguage *ProjectLanguages::find(const std::string &id) {
    for (const ProjectLanguage &language : all()) {
        if (language.id == id) { return &language; }
    }
    return nullptr;
}

} // namespace Panda
