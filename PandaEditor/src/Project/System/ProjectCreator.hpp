#pragma once

#include "SystemTools.hpp"

namespace Panda {

class ProjectCreator {
public:
    // A new project named `name` in the folder `path`, written in the language `language` (a
    // folder of the SDK: ProjectLanguages): a copy of the template every project begins with and of
    // the one of the language, with the name in place of the marks. false — the project was not made,
    // and `problem` says why.
    bool createProject(const std::string &name, const path_t &path, const std::string &language, std::string *problem);
};

} // namespace Panda
