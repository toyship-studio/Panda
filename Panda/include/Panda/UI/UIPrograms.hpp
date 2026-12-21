#pragma once

#include <Miren/Base.hpp>

namespace Panda {

// The two programs every UI of the engine is drawn with, for the graphics API of the build: the
// shaders of the PandaUI backend on Fern and Miren (PandaUI/backends/fern-miren/shaders), baked
// with the engine's own into `panda-ui/` of the resources. The backend knows nothing of the
// engine and takes its programs from whoever starts it; an application built on the engine —
// GameUI, the editor, a tool — starts its renderer with these:
//
//     renderer.init(UIPrograms::textured(), UIPrograms::rounded());
namespace UIPrograms {

    // Textured triangles: the text, the pictures, the fills.
    Miren::ProgramCreate textured();
    // The rounded rectangle from its distance field.
    Miren::ProgramCreate rounded();

} // namespace UIPrograms

} // namespace Panda
