#pragma once

#include <PandaUI/Core/TextureHandle.hpp>
#include <PandaUI/Rendering/DrawList.hpp>
#include <PandaUI/Rendering/Font.hpp>

#include <cstdint>
#include <unordered_map>

namespace PandaUI::GlfwOpenGL {

// PandaUI drawn with OpenGL 3.3 core: the two programs of the UI (textured triangles and the
// analytic rounded rectangles, both with the rounded clip of a command), the textures behind the
// PandaUI handles, and the draw of a draw list into the framebuffer that is bound. It knows
// nothing of windows: any application with a context of OpenGL 3.3 or newer can draw PandaUI
// with it (the functions are loaded by the name through `init`).
//
// The objects it makes — programs, buffers, textures — are shared by the contexts of one share
// group, so one renderer draws every window of an application whose contexts share with the
// first one (Application does so). Call it with the context of the window current.
class Renderer final {
public:
    // Finds a function of the current OpenGL context by its name (glfwGetProcAddress).
    using LoadProc = void *(*)(const char *name);

    Renderer() = default;
    ~Renderer();
    Renderer(const Renderer &) = delete;
    Renderer &operator=(const Renderer &) = delete;

    // With a context current. false — the context is older than 3.3 or a program did not build
    // (the reason goes to stderr).
    bool init(LoadProc loader);
    void shutdown();
    bool isInitialized() const {
        return m_initialized;
    }

    // RGBA8 pixels, the first row the top one. A handle that is not valid — no pixels.
    TextureHandle createTextureRGBA8(const uint8_t *pixels, uint16_t width, uint16_t height);
    // New pixels behind an existing handle: every view holding it draws them from the next frame.
    bool replaceTextureRGBA8(TextureHandle handle, const uint8_t *pixels, uint16_t width, uint16_t height);
    // The views still holding the handle draw white from the next frame.
    void destroyTexture(TextureHandle handle);
    // The texture of a font atlas, for FontAtlas::createFromMemory: `renderer` is a Renderer.
    static TextureHandle createFontAtlasTexture(void *renderer, const FontAtlas::AtlasData &atlas);

    // Draws the list into the framebuffer that is bound, over what is there: the viewport is set
    // to the size of the list in pixels (its size in points by its scale). Clearing and
    // presenting are the caller's. The state is left as the UI needs it, not as it was found:
    // blending on, the depth, stencil, scissor and face culling tests off, no program, vertex
    // array or texture bound — an application that draws a scene of its own sets its state anew.
    void render(const DrawListView &drawList);
    void render(const DrawList &drawList) {
        render(drawList.view());
    }

private:
    struct Program {
        unsigned int id = 0;
        int projection = -1;
        int maskRect = -1;
        int maskRadii = -1;
        int maskParams = -1;
        int maskToLocal0 = -1;
        int maskToLocal1 = -1;
        int texture = -1;
    };
    bool build(Program &program, const char *fragmentSource, const char *name);

    Program m_textured;
    Program m_rounded;
    unsigned int m_vertexBuffer = 0;
    unsigned int m_indexBuffer = 0;
    unsigned int m_whiteTexture = 0;
    std::unordered_map<uint64_t, unsigned int> m_textures;
    uint64_t m_nextTextureId = 1;
    bool m_initialized = false;
};

} // namespace PandaUI::GlfwOpenGL
