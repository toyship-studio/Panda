#pragma once

#include "SystemTools.hpp"

namespace Panda {

class ProjectCreator {
public:
    // A new project named `name` in the folder `path`, written in the language `language` (a
    // folder of the SDK: ProjectLanguages). It is the template of the editor — what a project is
    // in any language: its settings, its world, the Export project, the notes for an agent — and
    // over it the template of the language: the script library with its first script. false —
    // no project was made, and `problem` says why.
    bool createProject(const std::string &name, const path_t &path, const std::string &language, std::string *problem);
};

} // namespace Panda
