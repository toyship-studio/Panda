#pragma once

#include <Panda/Assets/Base/Path.hpp>

#include <string>

namespace Panda {

// A file of a project in the external editor of the user: the text form of the file, and both
// files of a shader. How the program is started is SystemTools::openInEditor.
class ExternalEditor final {
public:
    // editor — a command of the editor settings (EditorExternalToolsSettings::editorOf); line and
    // column — a place in the file, 0 — none.
    static void open(const std::string &editor, const path_t &path, int line = 0, int column = 0);
};

} // namespace Panda
