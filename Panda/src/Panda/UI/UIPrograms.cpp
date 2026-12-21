#include "Panda/UI/UIPrograms.hpp"

#include "Panda/Assets/Base/AssetImporterBase.hpp"

namespace Panda::UIPrograms {

Miren::ProgramCreate textured() {
    return AssetImporterBase::loadShaderProgram("panda-ui/ui.vert", "panda-ui/ui.frag");
}

Miren::ProgramCreate rounded() {
    return AssetImporterBase::loadShaderProgram("panda-ui/ui_sdf.vert", "panda-ui/ui_sdf.frag");
}

} // namespace Panda::UIPrograms
