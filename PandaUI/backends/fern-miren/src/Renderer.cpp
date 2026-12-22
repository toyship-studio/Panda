#include "PandaUIFernMiren/Renderer.hpp"

#include <Foundation/Logger.hpp>
#include <Foundation/Profile.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_map>
#include <unordered_set>

namespace PandaUI::FernMiren {

namespace {

    // Where a draw list lands: the viewport of the view in the pixels of its target, the origin
    // at the bottom left as Miren counts, and the pixels a point of the list takes there. A view
    // made with a viewport says where — the points of the list cover it; a view made without one
    // covers its target, which then has the size the list was laid out for.
    struct Landing {
        Miren::Rect viewport;
        Size scale;
    };

    Landing landingOf(const DrawListView &drawList, Miren::ViewId view) {
        Landing landing;
        landing.viewport = Miren::getViewport(view);
        if (landing.viewport.isZero()) {
            landing.scale = drawList.dpiScale;
            landing.viewport.size = Miren::Size(
                static_cast<int>(std::ceil(drawList.viewportSize.width * drawList.dpiScale.width)),
                static_cast<int>(std::ceil(drawList.viewportSize.height * drawList.dpiScale.height))
            );
        } else {
            landing.scale = Size(
                static_cast<float>(landing.viewport.size.width) / drawList.viewportSize.width,
                static_cast<float>(landing.viewport.size.height) / drawList.viewportSize.height
            );
        }
        return landing;
    }

    // The clip of a command as the scissor of its draw: PandaUI counts points from the top left
    // of its viewport, Miren pixels from the bottom left of the target. false — nothing of the
    // clip is inside the viewport, and the command has nothing to draw. (An empty scissor cannot
    // say that: to Miren the zero rectangle is no scissor at all.)
    bool toMirenScissor(const Rect &clip, const DrawListView &drawList, const Landing &landing, Miren::Rect &scissor) {
        const float width = static_cast<float>(landing.viewport.size.width);
        const float height = static_cast<float>(landing.viewport.size.height);
        const float top = drawList.viewportSize.height - clip.origin.y; // points above the bottom edge
        const int x0 = static_cast<int>(std::clamp(std::floor(clip.origin.x * landing.scale.width), 0.f, width));
        const int x1 = static_cast<int>(
            std::clamp(std::ceil((clip.origin.x + clip.size.width) * landing.scale.width), 0.f, width)
        );
        const int y0 =
            static_cast<int>(std::clamp(std::floor((top - clip.size.height) * landing.scale.height), 0.f, height));
        const int y1 = static_cast<int>(std::clamp(std::ceil(top * landing.scale.height), 0.f, height));
        if (x1 <= x0 || y1 <= y0) { return false; }
        scissor = Miren::Rect(landing.viewport.origin.x + x0, landing.viewport.origin.y + y0, x1 - x0, y1 - y0);
        return true;
    }

    // What the UI asks of a texture, whatever its pixels are.
    void applySampling(Miren::TextureCreate &create) {
        create.m_wrap = Miren::TextureWrapMode::CLAMP;
        create.m_minFiltering = Miren::TextureFiltering::LINEAR;
        create.m_magFiltering = Miren::TextureFiltering::LINEAR;
    }

} // namespace

struct Renderer::Data {
    Miren::ProgramHandle shader;
    Miren::ProgramHandle sdfShader; // analytic rounded rectangles (RoundedSDF)
    Miren::VertexLayoutHandle vertexLayout;
    Miren::TextureHandle whiteTexture;
    std::unordered_map<uint64_t, Miren::TextureHandle> textures;
    std::unordered_set<uint64_t> wrapped; // someone else's textures: forgotten, never deleted
    uint64_t nextTextureId = 1;
    bool initialized = false;
    bool saidNoRoom = false; // a list that did not fit in the frame was reported

    TextureHandle add(Miren::TextureHandle native, Size size) {
        TextureHandle texture;
        texture.id = nextTextureId++;
        texture.size = size;
        textures[texture.id] = native;
        return texture;
    }
    void release(uint64_t id, Miren::TextureHandle native) {
        if (wrapped.erase(id) == 0 && native.isValid()) { Miren::deleteTexture(native); }
    }
};

Renderer::Renderer()
    : m_data(std::make_unique<Data>()) {}

Renderer::~Renderer() {
    shutdown();
}

void Renderer::init(Miren::ProgramCreate textured, Miren::ProgramCreate rounded) {
    if (m_data->initialized) {
        // The shaders changed hands with the call: a renderer that has its programs lets them go.
        for (Miren::ProgramCreate *unused : {&textured, &rounded}) {
            unused->m_vertexBinary.release();
            unused->m_fragmentBinary.release();
        }
        return;
    }
    m_data->shader = Miren::createProgram(textured);
    m_data->sdfShader = Miren::createProgram(rounded);

    Miren::VertexBufferLayoutData layoutData;
    layoutData.pushVec3(); // position
    layoutData.pushVec2(); // texCoord / localPos
    layoutData.pushVec4(); // color
    layoutData.pushVec4(); // sdfParams (half-size, radius, outline width)
    m_data->vertexLayout = Miren::createVertexLayout(layoutData);

    const uint8_t whitePixel[] = {255, 255, 255, 255};
    const TextureHandle white = createTextureRGBA8(whitePixel, 1, 1);
    if (const auto it = m_data->textures.find(white.id); it != m_data->textures.end()) {
        m_data->whiteTexture = it->second;
    }
    m_data->initialized = true;
}

void Renderer::shutdown() {
    if (!m_data->initialized) { return; }
    if (m_data->shader.isValid()) { Miren::deleteProgram(m_data->shader); }
    if (m_data->sdfShader.isValid()) { Miren::deleteProgram(m_data->sdfShader); }
    if (m_data->vertexLayout.isValid()) { Miren::deleteVertexLayout(m_data->vertexLayout); }
    for (auto &[id, native] : m_data->textures) {
        if (!m_data->wrapped.contains(id) && native.isValid()) { Miren::deleteTexture(native); }
    }
    *m_data = Data{};
}

TextureHandle Renderer::createTextureRGBA8(const uint8_t *pixels, uint16_t width, uint16_t height) {
    if (!pixels || width == 0 || height == 0) { return {}; }
    Miren::TextureCreate create;
    create.m_format = Miren::TextureFormat::RGBA8;
    create.m_width = width;
    create.m_height = height;
    create.m_data =
        Foundation::Memory::copying(pixels, static_cast<uint32_t>(width) * static_cast<uint32_t>(height) * 4);
    return createTexture(std::move(create));
}

TextureHandle Renderer::createTexture(Miren::TextureCreate create) {
    if (!create.m_data.data || create.m_width == 0 || create.m_height == 0) {
        create.m_data.release(); // the pixels changed hands with the call
        return {};
    }
    applySampling(create);
    const Size size(static_cast<float>(create.m_width), static_cast<float>(create.m_height));
    const Miren::TextureHandle native = Miren::createTexture(create);
    if (!native.isValid()) { return {}; } // Miren has no texture left to give and released the pixels
    return m_data->add(native, size);
}

TextureHandle Renderer::wrapNativeTexture(Miren::TextureHandle native, Size size) {
    if (!native.isValid()) { return {}; }
    const TextureHandle texture = m_data->add(native, size);
    m_data->wrapped.insert(texture.id);
    return texture;
}

bool Renderer::replaceTexture(TextureHandle handle, Miren::TextureCreate create) {
    auto it = m_data->textures.find(handle.id);
    if (it == m_data->textures.end() || !create.m_data.data || create.m_width == 0 || create.m_height == 0) {
        create.m_data.release(); // the pixels changed hands with the call
        return false;
    }
    applySampling(create);
    const Miren::TextureHandle native = Miren::createTexture(create);
    if (!native.isValid()) { return false; } // released by Miren; the handle keeps what it draws
    m_data->release(handle.id, it->second);
    it->second = native;
    return true;
}

void Renderer::destroyTexture(TextureHandle handle) {
    auto it = m_data->textures.find(handle.id);
    if (it == m_data->textures.end()) { return; }
    m_data->release(handle.id, it->second);
    m_data->textures.erase(it);
}

TextureHandle Renderer::createFontAtlasTexture(void *renderer, const FontAtlas::AtlasData &atlas) {
    return static_cast<Renderer *>(renderer)->createTextureRGBA8(atlas.rgbaPixels, atlas.width, atlas.height);
}

void Renderer::render(const DrawListView &drawList, Miren::ViewId view) {
    PANDA_PROFILE_SCOPE_N("PandaUI::FernMiren::Renderer::render");
    if (!m_data->initialized || drawList.verticesCount == 0 || drawList.indicesCount == 0 ||
        drawList.commandsCount == 0) {
        return;
    }
    // A list that was laid out for no area, or a view of none: there is nothing to see.
    if (drawList.viewportSize.width <= 0.f || drawList.viewportSize.height <= 0.f) { return; }
    const Landing landing = landingOf(drawList, view);
    if (landing.viewport.size.width <= 0 || landing.viewport.size.height <= 0) { return; }

    // The transient buffers are the frame's, shared by everything it draws: a single list has its
    // cap, several lists and the rest of the frame together have none. Miren writes what it is
    // asked for, so a list that does not fit in what is left is not drawn.
    const uint64_t vertexBytes = static_cast<uint64_t>(drawList.verticesCount) * sizeof(DrawVertex);
    const uint32_t vertexRoom = Miren::availTransientVertexBuffer();
    const uint32_t indexRoom = Miren::availTransientIndexBuffer();
    if (vertexBytes > vertexRoom || drawList.indicesCount > indexRoom) {
        if (!m_data->saidNoRoom) {
            m_data->saidNoRoom = true;
            LOG_ERROR(
                "PandaUI: a draw list of %u vertices and %u indices does not fit in what the frame has left of "
                "Miren's transient buffers (%u bytes, %u indices) and is not drawn",
                drawList.verticesCount,
                drawList.indicesCount,
                vertexRoom,
                indexRoom
            );
        }
        return;
    }

    Miren::TransientVertexBuffer tvb;
    const uint32_t vbSize = static_cast<uint32_t>(vertexBytes);
    Miren::allocTransientVertexBuffer(&tvb, vbSize);
    std::memcpy(tvb.data, drawList.vertices, vbSize);

    Miren::TransientIndexBuffer tib;
    Miren::allocTransientIndexBuffer(&tib, drawList.indicesCount);
    std::memcpy(tib.data, drawList.indices, drawList.indicesCount * sizeof(uint32_t));

    for (uint32_t i = 0; i < drawList.commandsCount; ++i) {
        const DrawCommand &command = drawList.commands[i];
        // Before anything of the draw is said: what is said stays for the next submit.
        Miren::Rect scissor;
        if (command.hasClip && !toMirenScissor(command.clipRect, drawList, landing, scissor)) { continue; }
        const bool isSdf = command.primitive == DrawPrimitive::RoundedSDF;
        const Miren::ProgramHandle program = isSdf ? m_data->sdfShader : m_data->shader;

        Miren::TextureHandle texture;
        if (!isSdf) {
            texture = m_data->whiteTexture; // a handle that was destroyed draws white
            auto textureIt = m_data->textures.find(command.texture.id);
            if (textureIt != m_data->textures.end()) { texture = textureIt->second; }
            if (!texture.isValid()) { continue; }
        }

        Miren::setState(MIREN_STATE_BLEND);
        Miren::addInputUniformBuffer("UBO", &drawList.viewProjection[0][0], sizeof(glm::mat4));
        // The mask of the command — its rounded or turned clip, unset when it has none: the
        // shaders fade the pixels outside it.
        Miren::addInputUniformBuffer("MASK", &command.mask, sizeof(DrawCommand::Mask));
        if (!isSdf) { Miren::addInputTexture("u_texture", texture); }
        Miren::setVertexLayout(m_data->vertexLayout);
        Miren::setVertexBuffer(tvb.handle, tvb.startVertex);
        Miren::setIndexBuffer(
            tib.handle,
            tib.startIndex + static_cast<intptr_t>(command.indexOffset * sizeof(uint32_t)),
            command.indexCount
        );
        if (command.hasClip) { Miren::setScissorRect(scissor); }
        Miren::submit(view, program);
    }
}

} // namespace PandaUI::FernMiren
