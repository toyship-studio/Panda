#pragma once

#include "SystemTools.hpp"

namespace Panda {

class ProjectCreator {
public:
    // A new project named `name` in the folder `path`, written in the language `language` (a
    // folder of the SDK: ProjectLanguages): a copy of the template of the language and of the assets
    // every project begins with, with the name in place of the marks. false — the project was not
    // made, and `problem` says why.
    bool createProject(const std::string &name, const path_t &path, const std::string &language, std::string *problem);
};

} // namespace Panda
