#pragma once

#include "PandaUI/Core/Base.hpp"
#include "PandaUI/Core/TextureHandle.hpp"

#include <cstdint>
#include <vector>

namespace PandaUI {

// Cap on the buffers of a single frame — asserted when geometry is written (PrimBuffer).
constexpr uint32_t MAX_VERTICES_COUNT = 100000;
constexpr uint32_t MAX_INDICES_COUNT = 160000;

// Primitive kind of a command — which shader the backend applies.
//  Textured     — the regular path: color * texture (fills, text, images, sharp rectangles).
//  RoundedSDF   — an analytic rounded rectangle via a signed distance field in the shader:
//                 perfect AA at any scale/DPI; a fill, a stroke and a shadow from a single distance.
enum class DrawPrimitive : uint8_t {
    Textured,
    RoundedSDF,
};

struct DrawVertex {
    glm::vec3 position;
    glm::vec2 textureCoords; // for RoundedSDF — the local pixel position relative to the shape center
    glm::vec4 color;
    // For RoundedSDF: x,y = half-size (px), z = radius (px), w = stroke width (0 = fill; under
    // zero = a shadow: the whole color under the shape, thinning to nothing -w away from its edge).
    // Unused for Textured.
    glm::vec4 sdfParams = glm::vec4(0.f);
};

struct DrawCommand {
    uint32_t indexOffset = 0;
    uint32_t indexCount = 0;
    TextureHandle texture;
    bool hasClip = false;
    Rect clipRect; // the scissor: the intersection of every clip of the view chain
    // A clip the scissor cannot make: rounded (a view with clipsToBounds and a corner radius), or
    // turned (one drawn inside a rotation). The shaders fade every pixel outside this rounded
    // rectangle. It is given in coordinates of its own, which `toLocal` takes a position of the
    // window to — the same points as the vertices while nothing transforms the clip. The innermost
    // such clip of the chain; the scissor still covers the rest. Laid out as the MASK uniform
    // buffer of the UI shaders, so a backend hands the vectors over as they are (the command
    // outlives the frame).
    struct Mask {
        glm::vec4 rect = glm::vec4(0.f);   // x, y, width, height in its own points
        glm::vec4 radii = glm::vec4(0.f);  // the corner radii: top left, top right, bottom right, bottom left
        glm::vec4 params = glm::vec4(0.f); // x: 1 when a mask is set
        // The two rows of the transform from the window to the points of the mask: for a position
        // (x, y) its own are (dot(toLocal0.xyz, (x, y, 1)), dot(toLocal1.xyz, (x, y, 1))).
        glm::vec4 toLocal0 = glm::vec4(1.f, 0.f, 0.f, 0.f);
        glm::vec4 toLocal1 = glm::vec4(0.f, 1.f, 0.f, 0.f);
    };
    Mask mask;
    DrawPrimitive primitive = DrawPrimitive::Textured;

    bool hasMask() const {
        return mask.params.x > 0.5f;
    }
};

struct DrawListView {
    const DrawVertex *vertices = nullptr;
    uint32_t verticesCount = 0;
    const uint32_t *indices = nullptr;
    uint32_t indicesCount = 0;
    const DrawCommand *commands = nullptr;
    uint32_t commandsCount = 0;
    glm::mat4 viewProjection = glm::mat4(1.f);
    Size viewportSize;
    Size dpiScale = Size(1.f, 1.f);
};

struct DrawList {
    std::vector<DrawVertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<DrawCommand> commands;
    glm::mat4 viewProjection = glm::mat4(1.f);
    Size viewportSize;
    Size dpiScale = Size(1.f, 1.f);

    void clear() {
        vertices.clear();
        indices.clear();
        commands.clear();
    }

    DrawListView view() const {
        DrawListView result;
        result.vertices = vertices.data();
        result.verticesCount = static_cast<uint32_t>(vertices.size());
        result.indices = indices.data();
        result.indicesCount = static_cast<uint32_t>(indices.size());
        result.commands = commands.data();
        result.commandsCount = static_cast<uint32_t>(commands.size());
        result.viewProjection = viewProjection;
        result.viewportSize = viewportSize;
        result.dpiScale = dpiScale;
        return result;
    }
};

} // namespace PandaUI
