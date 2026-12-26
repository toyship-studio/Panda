#include "PandaUIGlfwOpenGL/Renderer.hpp"

#include <glad/glad.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <string>

namespace PandaUI::GlfwOpenGL {

namespace {

    // The two programs share the vertex stage: a vertex of a draw list is the same for both
    // primitives (DrawVertex), and the position in UI points goes on to the rounded clip.
    const char *const VERTEX_SOURCE = R"(#version 330 core
layout(location = 0) in vec3 a_position;
layout(location = 1) in vec2 a_texCoord; // RoundedSDF: the position from the center of the shape
layout(location = 2) in vec4 a_color;
layout(location = 3) in vec4 a_params;   // RoundedSDF: DrawVertex::sdfParams

uniform mat4 u_projection;

out vec4 v_color;
out vec2 v_texCoord;
out vec4 v_params;
out vec2 v_maskPos;

void main() {
    gl_Position = u_projection * vec4(a_position, 1.0);
    v_color = a_color;
    v_texCoord = a_texCoord;
    v_params = a_params;
    v_maskPos = a_position.xy;
}
)";

    // The clip of a command the scissor cannot make (DrawCommand::mask), rounded or turned: the
    // rect x, y, w, h in points of its own, the radii of the corners (top left, top right, bottom
    // right, bottom left), params.x 1 when a mask is set, and the two rows of the transform that
    // takes a position of the window to those points. The beginning of both fragment stages.
    const char *const MASK_SOURCE = R"(#version 330 core
uniform vec4 u_maskRect;
uniform vec4 u_maskRadii;
uniform vec4 u_maskParams;
uniform vec4 u_maskToLocal0;
uniform vec4 u_maskToLocal1;

in vec4 v_color;
in vec2 v_texCoord;
in vec4 v_params;
in vec2 v_maskPos;

out vec4 o_color;

// Signed distance to a rectangle with a radius per corner (Inigo Quilez): the radius of the
// quadrant the point lies in. Negative inside, 0 on the boundary, positive outside.
float sdRoundedBoxCorners(vec2 p, vec2 b, vec4 r) {
    vec2 rightSide = (p.x > 0.0) ? r.yz : r.xw; // top right, bottom right : top left, bottom left
    float radius = (p.y > 0.0) ? rightSide.y : rightSide.x;
    vec2 q = abs(p) - b + radius;
    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - radius;
}

// The coverage of the clip at this pixel: 1 inside, an antialiased edge, 0 outside.
float maskCoverage(vec2 maskPos) {
    if (u_maskParams.x < 0.5) {
        return 1.0;
    }
    vec3 windowPos = vec3(maskPos, 1.0);
    vec2 localPos = vec2(dot(u_maskToLocal0.xyz, windowPos), dot(u_maskToLocal1.xyz, windowPos));
    vec2 center = u_maskRect.xy + u_maskRect.zw * 0.5;
    float d = sdRoundedBoxCorners(localPos - center, u_maskRect.zw * 0.5, u_maskRadii);
    float aa = max(fwidth(d), 1e-5);
    return clamp(0.5 - d / aa, 0.0, 1.0);
}
)";

    // DrawPrimitive::Textured: the color of the vertex by the texture (fills, text, images).
    const char *const TEXTURED_SOURCE = R"(
uniform sampler2D u_texture;

void main() {
    vec4 color = v_color * texture(u_texture, v_texCoord);
    color.a *= maskCoverage(v_maskPos);
    if (color.a <= 0.01) {
        discard;
    }
    o_color = color;
}
)";

    // DrawPrimitive::RoundedSDF: a rounded rectangle from its distance field — a fill, an outline
    // that goes inward from the edge, or a shadow that goes outward from it.
    const char *const ROUNDED_SOURCE = R"(
float sdRoundBox(vec2 p, vec2 b, float r) {
    vec2 q = abs(p) - b + r;
    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - r;
}

void main() {
    vec2 halfSize = v_params.xy;
    float radius = v_params.z;
    float border = v_params.w;

    float d = sdRoundBox(v_texCoord, halfSize, radius);
    // fwidth(d) is how much the distance changes over one pixel of the screen: an edge about a
    // pixel wide at any scale.
    float aa = max(fwidth(d), 1e-5);

    float alpha;
    if (border > 0.0) {
        float outer = clamp(0.5 - d / aa, 0.0, 1.0);
        float inner = clamp(0.5 - (d + border) / aa, 0.0, 1.0);
        alpha = outer - inner;
    } else if (border < 0.0) {
        // A shadow: whole under the shape, thinning to nothing -border away from its edge.
        float away = clamp(d / -border, 0.0, 1.0);
        alpha = (1.0 - away) * (1.0 - away) * (1.0 + 1.5 * away);
    } else {
        alpha = clamp(0.5 - d / aa, 0.0, 1.0);
    }

    vec4 color = v_color;
    color.a *= alpha * maskCoverage(v_maskPos);
    if (color.a <= 0.003) {
        discard;
    }
    o_color = color;
}
)";

    GLuint compile(GLenum stage, const char *const *sources, int count, const char *name) {
        const GLuint shader = glCreateShader(stage);
        glShaderSource(shader, count, sources, nullptr);
        glCompileShader(shader);
        GLint ok = GL_FALSE;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
        if (ok == GL_TRUE) { return shader; }
        GLint length = 0;
        glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &length);
        std::string log(static_cast<size_t>(std::max(length, 1)), '\0');
        glGetShaderInfoLog(shader, length, nullptr, log.data());
        std::fprintf(stderr, "PandaUI OpenGL: the %s shader of \"%s\" did not compile:\n%s\n",
                     stage == GL_VERTEX_SHADER ? "vertex" : "fragment", name, log.c_str());
        glDeleteShader(shader);
        return 0;
    }

    GLuint createTexture(const uint8_t *pixels, uint16_t width, uint16_t height) {
        GLuint texture = 0;
        glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        glBindTexture(GL_TEXTURE_2D, 0);
        return texture;
    }

    struct Scissor {
        int x = 0, y = 0, width = 0, height = 0;
    };

    // The clip of a command in the pixels of the target: PandaUI counts points from the top left,
    // OpenGL pixels from the bottom left. An empty result — nothing of the command is seen.
    Scissor toScissor(const Rect &rect, Size viewportSize, Size dpiScale, int targetWidth, int targetHeight) {
        int x0 = static_cast<int>(std::floor(rect.origin.x * dpiScale.width));
        int x1 = static_cast<int>(std::ceil((rect.origin.x + rect.size.width) * dpiScale.width));
        int y0 = static_cast<int>(std::floor((viewportSize.height - rect.origin.y - rect.size.height) * dpiScale.height));
        int y1 = static_cast<int>(std::ceil((viewportSize.height - rect.origin.y) * dpiScale.height));
        x0 = std::clamp(x0, 0, targetWidth);
        x1 = std::clamp(x1, 0, targetWidth);
        y0 = std::clamp(y0, 0, targetHeight);
        y1 = std::clamp(y1, 0, targetHeight);
        Scissor scissor;
        if (x1 <= x0 || y1 <= y0) { return scissor; }
        scissor.x = x0;
        scissor.y = y0;
        scissor.width = x1 - x0;
        scissor.height = y1 - y0;
        return scissor;
    }

} // namespace

Renderer::~Renderer() {
    // The objects die with their context; an application that outlives the renderer calls
    // shutdown itself, while the context is still there.
}

bool Renderer::build(Program &program, const char *fragmentSource, const char *name) {
    const char *vertexSources[] = {VERTEX_SOURCE};
    const char *fragmentSources[] = {MASK_SOURCE, fragmentSource};
    const GLuint vertex = compile(GL_VERTEX_SHADER, vertexSources, 1, name);
    const GLuint fragment = compile(GL_FRAGMENT_SHADER, fragmentSources, 2, name);
    if (vertex == 0 || fragment == 0) {
        if (vertex != 0) { glDeleteShader(vertex); }
        if (fragment != 0) { glDeleteShader(fragment); }
        return false;
    }
    program.id = glCreateProgram();
    glAttachShader(program.id, vertex);
    glAttachShader(program.id, fragment);
    glLinkProgram(program.id);
    glDeleteShader(vertex);
    glDeleteShader(fragment);
    GLint ok = GL_FALSE;
    glGetProgramiv(program.id, GL_LINK_STATUS, &ok);
    if (ok != GL_TRUE) {
        GLint length = 0;
        glGetProgramiv(program.id, GL_INFO_LOG_LENGTH, &length);
        std::string log(static_cast<size_t>(std::max(length, 1)), '\0');
        glGetProgramInfoLog(program.id, length, nullptr, log.data());
        std::fprintf(stderr, "PandaUI OpenGL: the program \"%s\" did not link:\n%s\n", name, log.c_str());
        glDeleteProgram(program.id);
        program.id = 0;
        return false;
    }
    program.projection = glGetUniformLocation(program.id, "u_projection");
    program.maskRect = glGetUniformLocation(program.id, "u_maskRect");
    program.maskRadii = glGetUniformLocation(program.id, "u_maskRadii");
    program.maskParams = glGetUniformLocation(program.id, "u_maskParams");
    program.maskToLocal0 = glGetUniformLocation(program.id, "u_maskToLocal0");
    program.maskToLocal1 = glGetUniformLocation(program.id, "u_maskToLocal1");
    program.texture = glGetUniformLocation(program.id, "u_texture");
    return true;
}

bool Renderer::init(LoadProc loader) {
    if (m_initialized) { return true; }
    if (loader == nullptr || !gladLoadGLLoader(static_cast<GLADloadproc>(loader))) {
        std::fprintf(stderr, "PandaUI OpenGL: the functions of the context could not be loaded\n");
        return false;
    }
    if (GLVersion.major < 3 || (GLVersion.major == 3 && GLVersion.minor < 3)) {
        std::fprintf(stderr, "PandaUI OpenGL: the context is OpenGL %d.%d, 3.3 is needed\n", GLVersion.major, GLVersion.minor);
        return false;
    }
    if (!build(m_textured, TEXTURED_SOURCE, "textured") || !build(m_rounded, ROUNDED_SOURCE, "rounded")) {
        shutdown();
        return false;
    }
    glGenBuffers(1, &m_vertexBuffer);
    glGenBuffers(1, &m_indexBuffer);
    const uint8_t white[] = {255, 255, 255, 255};
    m_whiteTexture = createTexture(white, 1, 1);
    m_initialized = true;
    return true;
}

void Renderer::shutdown() {
    for (Program *program : {&m_textured, &m_rounded}) {
        if (program->id != 0) { glDeleteProgram(program->id); }
        *program = Program();
    }
    if (m_vertexBuffer != 0) { glDeleteBuffers(1, &m_vertexBuffer); }
    if (m_indexBuffer != 0) { glDeleteBuffers(1, &m_indexBuffer); }
    if (m_whiteTexture != 0) { glDeleteTextures(1, &m_whiteTexture); }
    for (const auto &[id, texture] : m_textures) { glDeleteTextures(1, &texture); }
    m_textures.clear();
    m_vertexBuffer = 0;
    m_indexBuffer = 0;
    m_whiteTexture = 0;
    m_initialized = false;
}

TextureHandle Renderer::createTextureRGBA8(const uint8_t *pixels, uint16_t width, uint16_t height) {
    if (!m_initialized || pixels == nullptr || width == 0 || height == 0) { return {}; }
    TextureHandle handle;
    handle.id = m_nextTextureId++;
    handle.size = Size(static_cast<float>(width), static_cast<float>(height));
    m_textures[handle.id] = createTexture(pixels, width, height);
    return handle;
}

bool Renderer::replaceTextureRGBA8(TextureHandle handle, const uint8_t *pixels, uint16_t width, uint16_t height) {
    const auto it = m_textures.find(handle.id);
    if (it == m_textures.end() || pixels == nullptr || width == 0 || height == 0) { return false; }
    glDeleteTextures(1, &it->second);
    it->second = createTexture(pixels, width, height);
    return true;
}

void Renderer::destroyTexture(TextureHandle handle) {
    const auto it = m_textures.find(handle.id);
    if (it == m_textures.end()) { return; }
    glDeleteTextures(1, &it->second);
    m_textures.erase(it);
}

TextureHandle Renderer::createFontAtlasTexture(void *renderer, const FontAtlas::AtlasData &atlas) {
    return static_cast<Renderer *>(renderer)->createTextureRGBA8(atlas.rgbaPixels, atlas.width, atlas.height);
}

void Renderer::render(const DrawListView &drawList) {
    if (!m_initialized || drawList.verticesCount == 0 || drawList.indicesCount == 0 || drawList.commandsCount == 0) { return; }
    const int targetWidth = static_cast<int>(std::ceil(drawList.viewportSize.width * drawList.dpiScale.width));
    const int targetHeight = static_cast<int>(std::ceil(drawList.viewportSize.height * drawList.dpiScale.height));
    if (targetWidth <= 0 || targetHeight <= 0) { return; }

    // What the UI is drawn with: straight alpha over what is there, no depth, both faces.
    glViewport(0, 0, targetWidth, targetHeight);
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_FRAMEBUFFER_SRGB); // the colors of a theme are written as they are
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);

    // A vertex array belongs to one context, the buffers to the whole share group: the array is
    // made for the call, so one renderer draws the windows of several contexts.
    GLuint vertexArray = 0;
    glGenVertexArrays(1, &vertexArray);
    glBindVertexArray(vertexArray);
    glBindBuffer(GL_ARRAY_BUFFER, m_vertexBuffer);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(drawList.verticesCount * sizeof(DrawVertex)), drawList.vertices, GL_STREAM_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_indexBuffer);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(drawList.indicesCount * sizeof(uint32_t)), drawList.indices, GL_STREAM_DRAW);
    const GLsizei stride = static_cast<GLsizei>(sizeof(DrawVertex));
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void *>(offsetof(DrawVertex, position)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void *>(offsetof(DrawVertex, textureCoords)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void *>(offsetof(DrawVertex, color)));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void *>(offsetof(DrawVertex, sdfParams)));
    glActiveTexture(GL_TEXTURE0);

    const Program *bound = nullptr;
    for (uint32_t i = 0; i < drawList.commandsCount; ++i) {
        const DrawCommand &command = drawList.commands[i];
        if (command.indexCount == 0) { continue; }
        if (command.hasClip) {
            const Scissor scissor = toScissor(command.clipRect, drawList.viewportSize, drawList.dpiScale, targetWidth, targetHeight);
            if (scissor.width == 0) { continue; }
            glEnable(GL_SCISSOR_TEST);
            glScissor(scissor.x, scissor.y, scissor.width, scissor.height);
        } else {
            glDisable(GL_SCISSOR_TEST);
        }
        const bool rounded = command.primitive == DrawPrimitive::RoundedSDF;
        const Program &program = rounded ? m_rounded : m_textured;
        if (bound != &program) {
            bound = &program;
            glUseProgram(program.id);
            glUniformMatrix4fv(program.projection, 1, GL_FALSE, &drawList.viewProjection[0][0]);
            if (program.texture >= 0) { glUniform1i(program.texture, 0); }
        }
        glUniform4fv(program.maskRect, 1, &command.mask.rect.x);
        glUniform4fv(program.maskRadii, 1, &command.mask.radii.x);
        glUniform4fv(program.maskParams, 1, &command.mask.params.x);
        glUniform4fv(program.maskToLocal0, 1, &command.mask.toLocal0.x);
        glUniform4fv(program.maskToLocal1, 1, &command.mask.toLocal1.x);
        if (!rounded) {
            // A handle that was destroyed draws white.
            const auto texture = m_textures.find(command.texture.id);
            glBindTexture(GL_TEXTURE_2D, texture != m_textures.end() ? texture->second : m_whiteTexture);
        }
        glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(command.indexCount), GL_UNSIGNED_INT,
                       reinterpret_cast<const void *>(static_cast<uintptr_t>(command.indexOffset) * sizeof(uint32_t)));
    }

    glDisable(GL_SCISSOR_TEST);
    glBindTexture(GL_TEXTURE_2D, 0);
    glUseProgram(0);
    glBindVertexArray(0);
    glDeleteVertexArrays(1, &vertexArray);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

} // namespace PandaUI::GlfwOpenGL
