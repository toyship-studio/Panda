#pragma once

#include <Miren/Miren.hpp>
#include <PandaUI/Core/TextureHandle.hpp>
#include <PandaUI/Rendering/DrawList.hpp>
#include <PandaUI/Rendering/Font.hpp>

#include <cstdint>
#include <memory>

namespace PandaUI::FernMiren {

// PandaUI drawn with Miren: the two programs of the UI (textured triangles and the analytic
// rounded rectangles), the textures behind the PandaUI handles and the submit of a draw list
// into a view. It knows nothing of windows: a view is whatever the caller draws into — a window,
// a texture, a part of either. An application has one for all its contexts: the textures live
// and die with it.
//
// Memory given to it (the shaders of init, the pixels of createTexture and replaceTexture)
// changes hands with the call, also when the call refuses: the renderer releases what it does
// not pass on to Miren, and the caller never does.
class Renderer final {
public:
    Renderer();
    ~Renderer();

    // The two programs are the shaders of this backend (`shaders/`: `ui` and `ui_sdf`, a vertex
    // and a fragment stage each) in the language of the graphics API the build draws with.
    // Cooking them is the caller's, with what cooks its own shaders (Miren/Readme.md, "Shaders");
    // the renderer makes the programs of them and owns those.
    void init(Miren::ProgramCreate textured, Miren::ProgramCreate rounded);
    void shutdown();

    TextureHandle createTextureRGBA8(const uint8_t *pixels, uint16_t width, uint16_t height);
    // From decoded pixels of any format Miren takes: the decode may run on a worker, this part
    // runs on the thread that calls Miren. The sampling is set here: linear, clamped. An invalid
    // handle — there are no pixels or no size, or Miren has no texture left to give.
    TextureHandle createTexture(Miren::TextureCreate create);
    // A texture that exists already (the color target a viewport renders into) under a PandaUI
    // handle, without a copy. It does not change hands: destroyTexture and shutdown forget it and
    // leave it alive.
    TextureHandle wrapNativeTexture(Miren::TextureHandle native, Size size);
    // New pixels behind an existing handle: every view holding the handle draws them from the next
    // frame. false — the handle is unknown or the pixels are empty, and the handle draws what it
    // drew.
    bool replaceTexture(TextureHandle handle, Miren::TextureCreate create);
    // The views holding the handle draw white from the next frame. An unknown handle is ignored.
    void destroyTexture(TextureHandle handle);
    // The texture of a font atlas, for FontAtlas::createFromMemory: `renderer` is a Renderer.
    static TextureHandle createFontAtlasTexture(void *renderer, const FontAtlas::AtlasData &atlas);

    // The list into a view of the frame being built. The points of the list cover the viewport of
    // the view, wherever in its target that viewport is (a view made without one covers its
    // target), and the clips of the commands are counted there; a command whose clip has nothing
    // inside the viewport is not drawn. The vertices go through the transient buffers of Miren,
    // which every list of the frame shares with the rest of what the frame draws: a list that
    // does not fit in what is left is not drawn at all, and the log says so once.
    void render(const DrawListView &drawList, Miren::ViewId view);
    void render(const DrawList &drawList, Miren::ViewId view) {
        render(drawList.view(), view);
    }

private:
    struct Data;
    std::unique_ptr<Data> m_data;
};

} // namespace PandaUI::FernMiren
