#include "Project/System/ExternalEditor.hpp"

#include "Project/System/ProjectLanguages.hpp"
#include "Project/System/SystemTools.hpp"

#include <algorithm>
#include <filesystem>
#include <iterator>
#include <string>

namespace Panda {

namespace {

    constexpr const char *TEXT_EXTENSIONS[] = {
        ".world",
        ".mat",
        ".json",
        ".hlsl",
        ".hlsli",
        ".txt",
        ".md",
        ".cpp",
        ".hpp",
        ".h",
        ".c",
        ".cmake",
        ".gltf",
        ".pmeta",
    };

    // The sources of a language the SDK has (.swift, .rs) are text as well.
    bool isText(const std::string &extension) {
        if (std::find(std::begin(TEXT_EXTENSIONS), std::end(TEXT_EXTENSIONS), extension) != std::end(TEXT_EXTENSIONS)) {
            return true;
        }
        for (const ProjectLanguage &language : ProjectLanguages::all()) {
            const auto &extensions = language.extensions;
            if (std::find(extensions.begin(), extensions.end(), extension) != extensions.end()) { return true; }
        }
        return false;
    }

    // A text file opens as it is; a binary asset (a texture, a model) is described by its sidecar.
    path_t textFormOf(const path_t &path) {
        if (isText(path.extension().string())) { return path; }
        path_t sidecar = path;
        sidecar += ".pmeta";
        return std::filesystem::exists(sidecar) ? sidecar : path;
    }

    // The fragment shader of a vertex one; empty — the file is no vertex shader, or it has none.
    path_t fragmentOf(const path_t &path) {
        const std::string name = path.filename().string();
        const std::string suffix = "vert.hlsl";
        if (name.size() <= suffix.size() || !name.ends_with(suffix)) { return {}; }
        path_t fragment = path;
        fragment.replace_filename(name.substr(0, name.size() - suffix.size()) + "frag.hlsl");
        return std::filesystem::exists(fragment) ? fragment : path_t();
    }

} // namespace

void ExternalEditor::open(const std::string &editor, const path_t &path, int line, int column) {
    if (path.empty()) { return; }
    const path_t target = textFormOf(path);
    // A place is of the file that was named: not of the sidecar that stands in for a binary one.
    const bool placed = target == path;
    SystemTools::openInEditor(editor, target, placed ? line : 0, placed ? column : 0);
    if (line > 0) { return; } // a place of one file: its pair is not opened next to it
    if (const path_t fragment = fragmentOf(path); !fragment.empty()) { SystemTools::openInEditor(editor, fragment); }
}

} // namespace Panda
