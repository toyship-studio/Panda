#pragma once

#include <Panda/Assets/Base/Path.hpp>

#include <string>
#include <vector>

namespace Panda {

// A language a project is written in: a folder of the SDK of this editor (<sdk>/languages/<id>).
// Its language.json says what the editor has to know of the language; what a new project is a
// copy of (template/; its assets are those of every language) and how cmake builds its sources,
// where it does (language.cmake), are files of the same folder (context/bindings.md).
struct ProjectLanguage final {
    std::string id;                      // the name of the folder — the "language" of project.json: "cpp", "swift"
    std::string title;                   // as the editor shows it: "C++"
    std::vector<std::string> extensions; // of the files a build of the scripts compiles (".swift")
    // Files besides the sources whose change asks for a build of the scripts, from the root of a
    // project; "___PROJECTNAME___" stands for its name ("Scripts/___PROJECTNAME___/Cargo.toml").
    std::vector<std::string> buildFiles;
    // A regular expression (ECMAScript) whose first group is the name of a script class where
    // the sources declare one.
    std::string scriptClass;
    std::string build;    // what builds a project of the language (ProjectBuilder::of); empty — cmake
    std::string tool;     // a program it is built with besides ("cargo"); empty — none
    std::string toolHint; // what to say when that program is not on the machine
    path_t folder;
};

class ProjectLanguages final {
public:
    // The language of a project that names none.
    static constexpr const char *DEFAULT = "cpp";
    // The languages of the SDK, the default one first, the rest by their titles. Read once: the
    // SDK of an editor does not change while it runs. Empty — the editor has no SDK.
    static const std::vector<ProjectLanguage> &all();
    // nullptr — the SDK of this editor is not packaged for the language.
    static const ProjectLanguage *find(const std::string &id);
};

} // namespace Panda
