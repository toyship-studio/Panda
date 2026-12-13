// A turning cube on a window of Fern: a program of two shaders, a vertex layout, a vertex and an
// index buffer, a texture, two uniform blocks and a view with a depth test — what a frame of Miren
// is made of.
//
//     MirenCubeExample                           the window; Escape closes it
//     MirenCubeExample --screenshot <file.bmp>   one frame drawn into a texture and read back
//
// Miren takes shader text in the language of the graphics API the build draws with
// (Foundation::ACTIVE_GRAPHICS_API). The folder shaders/ holds the HLSL the cube was written in —
// Direct3D 11 compiles it as it is — and what it was cooked into for OpenGL and Metal.

#include <Fern/Events/KeyEvents.hpp>
#include <Fern/Fern.hpp>
#include <Foundation/GraphicsAPI.hpp>
#include <Miren/Miren.hpp>

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace {

// MARK: - A little of matrices

// 4×4, column-major, multiplying a column vector — the way the shaders read them.
struct Mat4 {
    float m[16] = {};
};

Mat4 identity() {
    Mat4 result;
    result.m[0] = result.m[5] = result.m[10] = result.m[15] = 1.f;
    return result;
}

Mat4 operator*(const Mat4 &a, const Mat4 &b) {
    Mat4 result;
    for (int column = 0; column < 4; column++) {
        for (int row = 0; row < 4; row++) {
            float sum = 0.f;
            for (int k = 0; k < 4; k++) { sum += a.m[k * 4 + row] * b.m[column * 4 + k]; }
            result.m[column * 4 + row] = sum;
        }
    }
    return result;
}

Mat4 translation(float x, float y, float z) {
    Mat4 result = identity();
    result.m[12] = x;
    result.m[13] = y;
    result.m[14] = z;
    return result;
}

Mat4 rotationX(float angle) {
    Mat4 result = identity();
    result.m[5] = std::cos(angle);
    result.m[6] = std::sin(angle);
    result.m[9] = -std::sin(angle);
    result.m[10] = std::cos(angle);
    return result;
}

Mat4 rotationY(float angle) {
    Mat4 result = identity();
    result.m[0] = std::cos(angle);
    result.m[2] = -std::sin(angle);
    result.m[8] = std::sin(angle);
    result.m[10] = std::cos(angle);
    return result;
}

// A perspective projection looking down -Z. The depth left after the division is the graphics
// API's own: -1..1 in OpenGL, 0..1 in Direct3D and Metal.
Mat4 perspective(float fieldOfView, float aspect, float zNear, float zFar) {
    const float focal = 1.f / std::tan(fieldOfView * 0.5f);
    Mat4 result;
    result.m[0] = focal / aspect;
    result.m[5] = focal;
    result.m[11] = -1.f;
    if (Foundation::ACTIVE_GRAPHICS_TRAITS.homogeneousDepth) {
        result.m[10] = (zFar + zNear) / (zNear - zFar);
        result.m[14] = 2.f * zFar * zNear / (zNear - zFar);
    } else {
        result.m[10] = zFar / (zNear - zFar);
        result.m[14] = zFar * zNear / (zNear - zFar);
    }
    return result;
}

// MARK: - The cube

struct Vertex {
    float position[3];
    float normal[3];
    float texCoord[2];
    uint8_t color[4];
};

// A side of the cube: where it looks, its two axes (right × up = normal, so the corners below go
// counter-clockwise seen from outside — the front of a triangle in Miren) and its color.
struct Side {
    float normal[3];
    float right[3];
    float up[3];
    uint8_t color[4];
};

const Side SIDES[6] = {
    {{0, 0, 1}, {1, 0, 0}, {0, 1, 0}, {232, 106, 92, 255}},   // front
    {{0, 0, -1}, {-1, 0, 0}, {0, 1, 0}, {92, 156, 232, 255}}, // back
    {{1, 0, 0}, {0, 0, -1}, {0, 1, 0}, {242, 193, 78, 255}},  // right
    {{-1, 0, 0}, {0, 0, 1}, {0, 1, 0}, {108, 197, 139, 255}}, // left
    {{0, 1, 0}, {1, 0, 0}, {0, 0, -1}, {244, 241, 234, 255}}, // top
    {{0, -1, 0}, {1, 0, 0}, {0, 0, 1}, {142, 124, 195, 255}}, // bottom
};

void makeCube(std::vector<Vertex> &vertices, std::vector<uint32_t> &indices) {
    // The corners of a side: bottom left, bottom right, top right, top left. A texture starts at
    // its top row, so the top of a side has v = 0.
    const float corners[4][4] = {{-1, -1, 0, 1}, {1, -1, 1, 1}, {1, 1, 1, 0}, {-1, 1, 0, 0}};
    for (const Side &side : SIDES) {
        const uint32_t first = static_cast<uint32_t>(vertices.size());
        for (const auto &corner : corners) {
            Vertex vertex;
            for (int axis = 0; axis < 3; axis++) {
                vertex.position[axis] =
                    0.5f * (side.normal[axis] + corner[0] * side.right[axis] + corner[1] * side.up[axis]);
                vertex.normal[axis] = side.normal[axis];
            }
            vertex.texCoord[0] = corner[2];
            vertex.texCoord[1] = corner[3];
            std::memcpy(vertex.color, side.color, sizeof(vertex.color));
            vertices.push_back(vertex);
        }
        for (uint32_t index : {0u, 1u, 2u, 0u, 2u, 3u}) { indices.push_back(first + index); }
    }
}

// The texture of a side, made here: a checker in a frame. The cell the data starts with is dark —
// it shows in the top left corner of every side.
Miren::TextureHandle makeTexture() {
    constexpr int SIZE = 64;
    constexpr int CELL = 8;
    std::vector<uint8_t> texels(SIZE * SIZE * 4);
    for (int y = 0; y < SIZE; y++) {
        for (int x = 0; x < SIZE; x++) {
            const bool frame = x < 2 || y < 2 || x >= SIZE - 2 || y >= SIZE - 2;
            const bool first = x / CELL == 0 && y / CELL == 0;
            const bool odd = ((x / CELL + y / CELL) & 1) != 0;
            const uint8_t value = frame ? 70 : first ? 110 : odd ? 215 : 255;
            uint8_t *texel = &texels[(y * SIZE + x) * 4];
            texel[0] = texel[1] = texel[2] = value;
            texel[3] = 255;
        }
    }
    Miren::TextureCreate create;
    create.m_format = Miren::TextureFormat::RGBA8;
    create.m_width = SIZE;
    create.m_height = SIZE;
    create.m_minFiltering = Miren::LINEAR;
    create.m_magFiltering = Miren::NEAREST;
    create.m_wrap = Miren::CLAMP;
    create.m_data = Foundation::Memory::copying(texels.data(), static_cast<uint32_t>(texels.size()));
    return Miren::createTexture(create);
}

// MARK: - Shaders

// The text of a stage for the graphics API of the build, with the zero a compiler of text expects.
Foundation::Memory readShader(const char *stage, uint32_t &size) {
    const Foundation::GraphicsAPI api = Foundation::ACTIVE_GRAPHICS_API;
    const char *language =
        api == Foundation::GraphicsAPI::D3D11 ? "hlsl" : api == Foundation::GraphicsAPI::Metal ? "msl" : "glsl";
    const std::string path = std::string(MIREN_EXAMPLE_SHADERS) + "/cube." + stage + "." + language;
    std::ifstream file(path, std::ios::binary);
    if (!file.is_open()) { std::fprintf(stderr, "cannot read %s\n", path.c_str()); }
    std::stringstream buffer;
    buffer << file.rdbuf();
    const std::string text = buffer.str();
    size = static_cast<uint32_t>(text.size());
    Foundation::Memory memory = Foundation::Memory::alloc(size + 1);
    std::memcpy(memory.data, text.data(), size);
    static_cast<char *>(memory.data)[size] = 0;
    return memory;
}

Miren::ProgramHandle makeProgram() {
    Miren::ProgramCreate create;
    create.m_vertexBinary = readShader("vert", create.m_vertexBinarySize);
    create.m_fragmentBinary = readShader("frag", create.m_fragmentBinarySize);
    return Miren::createProgram(create);
}

// MARK: - The picture file

// 24 bits a pixel, rows from the bottom up. `rows` are RGBA8 as Miren read them: starting at the
// bottom in OpenGL and at the top in Direct3D and Metal.
bool writeBmp(const std::string &path, const std::vector<uint8_t> &rows, int width, int height) {
    const uint32_t rowBytes = (static_cast<uint32_t>(width) * 3 + 3) & ~3u;
    const uint32_t dataBytes = rowBytes * static_cast<uint32_t>(height);
    uint8_t header[54] = {'B', 'M'};
    const auto put = [&](int at, uint32_t value) {
        for (int byte = 0; byte < 4; byte++) { header[at + byte] = static_cast<uint8_t>(value >> (byte * 8)); }
    };
    put(2, sizeof(header) + dataBytes);
    put(10, sizeof(header));
    put(14, 40);
    put(18, static_cast<uint32_t>(width));
    put(22, static_cast<uint32_t>(height));
    header[26] = 1;
    header[28] = 24;
    put(34, dataBytes);
    std::ofstream file(path, std::ios::binary);
    if (!file.is_open()) { return false; }
    file.write(reinterpret_cast<const char *>(header), sizeof(header));
    std::vector<uint8_t> row(rowBytes);
    for (int y = 0; y < height; y++) {
        const int source = Foundation::ACTIVE_GRAPHICS_TRAITS.originBottomLeft ? y : height - 1 - y;
        for (int x = 0; x < width; x++) {
            const uint8_t *pixel = &rows[(static_cast<size_t>(source) * width + x) * 4];
            row[x * 3 + 0] = pixel[2];
            row[x * 3 + 1] = pixel[1];
            row[x * 3 + 2] = pixel[0];
        }
        file.write(reinterpret_cast<const char *>(row.data()), rowBytes);
    }
    return file.good();
}

} // namespace

int main(int argc, const char **argv) {
    std::string screenshot;
    for (int i = 1; i < argc; i++) {
        if (std::strcmp(argv[i], "--screenshot") == 0 && i + 1 < argc) {
            screenshot = argv[++i];
        } else {
            std::fprintf(stderr, "usage: %s [--screenshot <file.bmp>]\n", argv[0]);
            return 2;
        }
    }

    // A picture is made behind the work of who is at the machine: the window does not ask for
    // the keyboard and takes no input.
    Fern::setUnattended(!screenshot.empty());
    Fern::initialize();
    Fern::Window *window =
        Fern::createWindow("Miren", Fern::Rect(120, 120, 800, 500), Fern::WindowState::WindowStateNormal);
    // Miren draws through the graphics context of the window, on a render thread of its own.
    Miren::initialize(window->getDrawingContext());

    Miren::ProgramHandle program = makeProgram();
    Miren::TextureHandle texture = makeTexture();

    // The layout says what a vertex is made of, in the order the vertex shader declares it.
    Miren::VertexBufferLayoutData layoutData;
    layoutData.pushVec3();           // position
    layoutData.pushVec3();           // normal
    layoutData.pushVec2();           // texCoord
    layoutData.push8BitRGBAColor();  // color
    Miren::VertexLayoutHandle layout = Miren::createVertexLayout(layoutData);
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    makeCube(vertices, indices);
    const uint32_t vertexBytes = static_cast<uint32_t>(vertices.size() * sizeof(Vertex));
    const uint32_t indexBytes = static_cast<uint32_t>(indices.size() * sizeof(uint32_t));
    Miren::VertexBufferHandle vertexBuffer =
        Miren::createVertexBuffer(Foundation::Memory::copying(vertices.data(), vertexBytes), vertexBytes, layout);
    Miren::IndexBufferHandle indexBuffer = Miren::createIndexBuffer(
        Foundation::Memory::copying(indices.data(), indexBytes), Miren::BufferElementType::UnsignedInt, indices.size()
    );

    // The blocks of the shaders (cbuffer UBO_VERT, cbuffer UBO_FRAG), field for field.
    struct VertexUniforms {
        Mat4 projViewMtx;
        Mat4 modelMtx;
    };
    struct FragmentUniforms {
        float lightDirection[4];
        float ambient[4];
    };
    // The light stands above the camera, a little to the left.
    const float light[3] = {-0.15f, 0.6f, 0.9f};
    const float lightLength = std::sqrt(light[0] * light[0] + light[1] * light[1] + light[2] * light[2]);
    const FragmentUniforms fragmentUniforms = {
        {light[0] / lightLength, light[1] / lightLength, light[2] / lightLength, 0.f}, {0.35f, 0.f, 0.f, 0.f}
    };

    // A frame: a view — the target, the part of it drawn into and what entering it erases — and
    // the draws submitted to it. Nothing is kept between frames: every frame says all of it anew.
    const auto encodeFrame = [&](Miren::FrameBufferHandle target, int width, int height, float turn, float tilt) {
        const Miren::ViewId view = Miren::addView({
            .frameBuffer = target,
            .viewport = Miren::Rect(0, 0, width, height),
            .clearColor = 0x1e2430ff,
        });
        VertexUniforms vertexUniforms;
        vertexUniforms.projViewMtx = perspective(0.8f, static_cast<float>(width) / static_cast<float>(height), 0.1f, 50.f) *
                                     translation(0.f, 0.f, -3.f);
        vertexUniforms.modelMtx = rotationX(tilt) * rotationY(turn);
        // The inputs of a draw are named as the shaders name them and are copied here.
        Miren::addInputUniformBuffer("UBO_VERT", &vertexUniforms, sizeof(vertexUniforms));
        Miren::addInputUniformBuffer("UBO_FRAG", &fragmentUniforms, sizeof(fragmentUniforms));
        Miren::addInputTexture("albedo", texture);
        Miren::setState(MIREN_STATE_DEPTH_TEST | MIREN_STATE_CULL_FACE);
        Miren::setVertexBuffer(vertexBuffer);
        Miren::setIndexBuffer(indexBuffer, 0, indices.size());
        Miren::submit(view, program);
    };

    int result = 0;
    if (screenshot.empty()) {
        const auto start = std::chrono::steady_clock::now();
        bool open = true;
        while (open) {
            Fern::pollEvents();
            Fern::EventQueue *queue = Fern::getEventQueue();
            while (Fern::Event *event = queue->poll()) {
                if (event->type == Fern::EventType::WindowCloseRequest || event->type == Fern::EventType::QuitRequest) {
                    open = false;
                } else if (event->type == Fern::EventType::KeyPressed) {
                    open = static_cast<const Fern::KeyPressedEvent *>(event)->key != Fern::Key::KEY_ESCAPE && open;
                }
            }
            queue->reset();
            // The back buffer of the window is in pixels: its size in points times the scale.
            const Fern::Size size = window->getSize();
            const Fern::Size scale = window->getDpi();
            const int width = static_cast<int>(size.width * scale.width);
            const int height = static_cast<int>(size.height * scale.height);
            const float seconds = std::chrono::duration<float>(std::chrono::steady_clock::now() - start).count();
            // An invalid framebuffer handle is the back buffer.
            if (width > 0 && height > 0) { encodeFrame(Miren::FrameBufferHandle(), width, height, seconds * 0.7f, 0.45f); }
            // Hands the frame to the render thread and waits for the display.
            Miren::frame();
        }
    } else {
        // A target of our own: a color texture and a depth one, bound into a framebuffer.
        constexpr int WIDTH = 960;
        constexpr int HEIGHT = 600;
        Miren::TextureCreate colorCreate;
        colorCreate.m_format = Miren::TextureFormat::RGBA8;
        colorCreate.m_width = WIDTH;
        colorCreate.m_height = HEIGHT;
        colorCreate.m_wrap = Miren::CLAMP;
        Miren::TextureHandle color = Miren::createTexture(colorCreate);
        Miren::TextureCreate depthCreate = colorCreate;
        depthCreate.m_format = Miren::TextureFormat::DEPTH24STENCIL8;
        Miren::TextureHandle depth = Miren::createTexture(depthCreate);
        Miren::FrameBufferAttachment attachments[2] = {color, depth};
        Miren::FrameBufferHandle target = Miren::createFrameBuffer(Miren::FrameBufferSpecification(attachments, 2));

        const auto frame = [&]() {
            Fern::pollEvents();
            encodeFrame(target, WIDTH, HEIGHT, -0.6f, 0.45f);
            return Miren::frame();
        };
        // The read is asked for while a frame is being said and runs after the draws of that
        // frame; the pixels are there when the frame number passes the one it returned.
        std::vector<uint8_t> pixels(WIDTH * HEIGHT * 4);
        frame();
        encodeFrame(target, WIDTH, HEIGHT, -0.6f, 0.45f);
        const uint32_t ready = Miren::readFrameBuffer(target, 0, 0, 0, WIDTH, HEIGHT, pixels.data());
        Miren::frame();
        while (Miren::getFrameNumber() <= ready) { frame(); }

        if (writeBmp(screenshot, pixels, WIDTH, HEIGHT)) {
            std::printf(
                "%s: %d x %d, drawn with %s\n",
                screenshot.c_str(), WIDTH, HEIGHT, Foundation::ACTIVE_GRAPHICS_TRAITS.shaderBackendName
            );
        } else {
            std::fprintf(stderr, "cannot write %s\n", screenshot.c_str());
            result = 1;
        }
        Miren::deleteFrameBuffer(target);
        Miren::deleteTexture(color);
        Miren::deleteTexture(depth);
    }

    Miren::deleteVertexBuffer(vertexBuffer);
    Miren::deleteIndexBuffer(indexBuffer);
    Miren::deleteVertexLayout(layout);
    Miren::deleteTexture(texture);
    Miren::deleteProgram(program);
    // The deletions are commands too: a frame carries them to the render thread.
    Miren::frame();

    Miren::terminate();
    Fern::disposeWindow(window);
    Fern::terminate();
    return result;
}
