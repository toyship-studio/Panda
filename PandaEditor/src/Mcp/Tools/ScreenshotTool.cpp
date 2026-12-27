#include "Mcp/Answers.hpp"
#include "Mcp/Picture.hpp"
#include "Mcp/Tools.hpp"

#include "App/EditorLayer.hpp"
#include "UI/EditorController.hpp"

#include <Fern/Window/Window.hpp>
#include <Foundation/GraphicsAPI.hpp>
#include <Miren/Miren.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <memory>

namespace Panda::McpTools {

namespace {

    // Frames the wanted viewport has rendered before it is read: its tab may have come forward a
    // frame ago, and the first frames of a surface are drawn at its old size.
    constexpr int LIVE_FRAMES = 3;
    constexpr int TIMEOUT_FRAMES = 180;

    // The target of a picture of a window: its chrome is drawn into it once more.
    class WindowTarget final {
    public:
        WindowTarget() = default;
        WindowTarget(const WindowTarget &) = delete;
        WindowTarget &operator=(const WindowTarget &) = delete;
        ~WindowTarget() {
            release();
        }

        void setSize(uint32_t width, uint32_t height) {
            if (m_texture.isValid() && width == m_width && height == m_height) { return; }
            release();
            Miren::TextureCreate create;
            create.m_width = width;
            create.m_height = height;
            create.m_format = Miren::TextureFormat::RGBA8;
            create.m_minFiltering = Miren::NEAREST;
            create.m_magFiltering = Miren::NEAREST;
            create.m_wrap = Miren::CLAMP;
            m_texture = Miren::createTexture(create);
            Miren::FrameBufferAttachment attachments[] = {m_texture};
            m_frameBuffer = Miren::createFrameBuffer(Miren::FrameBufferSpecification(attachments, 1));
            m_width = width;
            m_height = height;
        }
        Miren::TextureHandle texture() const {
            return m_texture;
        }
        Miren::ViewDescription view() const {
            return {
                .frameBuffer = m_frameBuffer,
                .viewport = Miren::Rect(0, 0, static_cast<int>(m_width), static_cast<int>(m_height)),
            };
        }

    private:
        void release() {
            if (!m_texture.isValid()) { return; }
            Miren::deleteFrameBuffer(m_frameBuffer);
            Miren::deleteTexture(m_texture);
        }

        Miren::TextureHandle m_texture;
        Miren::FrameBufferHandle m_frameBuffer;
        uint32_t m_width = 0;
        uint32_t m_height = 0;
    };

    // A screenshot in flight: the tab of the viewport comes forward, the viewport renders a few
    // frames, its output texture is read back from the GPU (two more frames), then the picture is
    // scaled and packed.
    struct Shot {
        std::string of; // "world", "game": a viewport; "window", "settings": the main and the second window
        ViewportKind view = ViewportKind::Scene;
        ViewportKind shownBefore = ViewportKind::Scene; // the viewport that rendered when the shot was asked for
        bool switched = false;                          // another tab was brought forward for the shot: it goes back
        int maxWidth = PICTURE_WIDTH;
        bool returnImage = true;
        path_t file;            // also written here; empty — not written
        double notBefore = 0.0; // the `wait` of the call
        int frames = 0;
        int liveFrames = 0;
        uint32_t readyFrame = 0; // Miren::getFrameNumber() at which the pixels are there
        uint32_t width = 0;
        uint32_t height = 0;
        // RGBA of the texture that is read; null — not asked for yet. The render command of the
        // readback holds it too, so it outlives a connection that went away.
        std::shared_ptr<std::vector<uint8_t>> pixels;

        bool ofWindow() const {
            return of == "window" || of == "settings";
        }
    };

    void showViewport(EditorLayer &editor, ViewportKind view) {
        if (!editor.controller()) { return; }
        if (view == ViewportKind::Scene) {
            editor.controller()->showWorldView();
        } else {
            editor.controller()->openGameView();
        }
    }

    void readPixels(Shot &shot, Miren::TextureHandle texture, uint32_t width, uint32_t height) {
        shot.width = width;
        shot.height = height;
        shot.pixels = std::make_shared<std::vector<uint8_t>>(static_cast<size_t>(width) * height * 4);
        // The command owns a reference of its own: the buffer lives until the render thread has
        // written it, whatever happens to the call.
        auto *keep = new std::shared_ptr<std::vector<uint8_t>>(shot.pixels);
        shot.readyFrame =
            Miren::readTexture(texture, Foundation::Memory(shot.pixels->data(), keep, [](void *, void *userData) {
                                   delete static_cast<std::shared_ptr<std::vector<uint8_t>> *>(userData);
                               }));
    }

    // false — the window has no size.
    bool shootWindow(EditorLayer &editor, WindowTarget &target, Shot &shot) {
        const bool second = shot.of == "settings";
        Fern::Window *window = second ? editor.ui().auxiliaryWindow() : editor.window();
        if (window == nullptr) { return false; }
        const Fern::Size size = window->getSize();
        const Fern::Size dpi = window->getDpi();
        const uint32_t width = static_cast<uint32_t>(size.width * dpi.width);
        const uint32_t height = static_cast<uint32_t>(size.height * dpi.height);
        if (width == 0 || height == 0) { return false; }
        target.setSize(width, height);
        if (second) {
            editor.ui().renderAuxiliaryTo(target.view());
        } else {
            editor.ui().renderTo(target.view());
        }
        readPixels(shot, target.texture(), width, height);
        return true;
    }

    Mcp::ToolResult finish(EditorLayer &editor, Shot &shot) {
        if (shot.switched) { showViewport(editor, shot.shownBefore); }
        const bool bottomUp = Foundation::ACTIVE_GRAPHICS_TRAITS.originBottomLeft;
        Picture picture =
            packPicture(shot.pixels->data(), shot.width, shot.height, bottomUp, static_cast<uint64_t>(shot.maxWidth));
        if (picture.png.empty()) { return Mcp::ToolResult::error("The picture could not be packed as PNG"); }
        if (!shot.file.empty()) {
            std::error_code error;
            std::filesystem::create_directories(shot.file.parent_path(), error);
            std::ofstream output(shot.file, std::ios::binary | std::ios::trunc);
            output.write(
                reinterpret_cast<const char *>(picture.png.data()), static_cast<std::streamsize>(picture.png.size())
            );
            output.close();
            if (!output) { return Mcp::ToolResult::error("The picture could not be written to " + shot.file.string()); }
        }
        Rain::Value answer = Rain::Value::object();
        answer.add("view", shot.of);
        answer.add("width", picture.width);
        answer.add("height", picture.height);
        if (!shot.file.empty()) { answer.add("file", shot.file.string()); }
        Mcp::ToolResult result = textResult(Rain::writeJson(answer));
        if (shot.returnImage) { result.png = std::move(picture.png); }
        return result;
    }

    std::optional<Mcp::ToolResult> step(EditorLayer &editor, WindowTarget &target, Shot &shot) {
        const auto failed = [&](std::string why) {
            if (shot.switched && hasProject(editor)) { showViewport(editor, shot.shownBefore); }
            return Mcp::ToolResult::error(std::move(why));
        };
        if (!hasProject(editor) && !shot.ofWindow()) { return failed("The project was closed"); }
        if (shot.pixels != nullptr) {
            if (Miren::getFrameNumber() < shot.readyFrame) { return std::nullopt; }
            return finish(editor, shot);
        }
        ++shot.frames;
        if (shot.ofWindow()) {
            // The window as it is: nothing comes forward for it. A frame passes first, so that what
            // an earlier call changed is on screen.
            if (shot.frames < 2 || nowSeconds() < shot.notBefore) { return std::nullopt; }
            if (!shootWindow(editor, target, shot)) { return failed("The window of the editor has no size"); }
            return std::nullopt;
        }
        // The view renders while the world tab shows it and is in front.
        const EditorViewports &viewports = editor.viewports();
        const ViewportSurface &surface = viewports.surface(shot.view);
        const bool live = viewports.live() == shot.view && viewports.isOnScreen() && surface.isReady() &&
                          surface.pixelWidth() > 0 && surface.pixelHeight() > 0;
        if (live) {
            if (++shot.liveFrames < LIVE_FRAMES || nowSeconds() < shot.notBefore) { return std::nullopt; }
            readPixels(shot, surface.result(), surface.pixelWidth(), surface.pixelHeight());
            return std::nullopt;
        }
        shot.liveFrames = 0;
        // The tab comes forward (again, should the user have switched away meanwhile).
        if (shot.frames % 30 == 1) {
            showViewport(editor, shot.view);
            shot.switched = true;
        }
        if (shot.frames <= TIMEOUT_FRAMES) { return std::nullopt; }
        return failed(
            "The " + shot.of +
            " view does not render. One of the two renders per frame — the one the world tab shows — and the tab of "
            "the active world has to be in front."
        );
    }

    Mcp::PendingResult
    screenshot(EditorLayer &editor, const std::shared_ptr<WindowTarget> &target, const Rain::Value &arguments) {
        auto shot = std::make_shared<Shot>();
        shot->of = Mcp::stringArgument(arguments, "view");
        // The window is there without a project (the start screen); a viewport is not.
        if (!hasProject(editor) && shot->of != "window") {
            return fail("No project is open in the editor: only the `window` view can be shot");
        }
        if (shot->of.empty()) { shot->of = editor.isPlaying() ? "game" : "world"; }
        if (shot->of == "settings" || shot->of == "export") {
            shot->of = "settings"; // the second window, whatever it shows
            if (editor.ui().auxiliaryWindow() == nullptr) {
                return fail(
                    "That window is closed: `show` or the command settings.open opens the Settings, the command "
                    "export.open — the Export window"
                );
            }
        } else if (shot->of != "world" && shot->of != "game" && shot->of != "window") {
            return fail("view is \"world\", \"game\", \"window\", \"settings\" or \"export\"");
        }
        shot->view = shot->of == "game" ? ViewportKind::Game : ViewportKind::Scene;
        // A viewport shows a world: with none open there is nothing to shoot but the window.
        if (!shot->ofWindow() && !editor.hasWorld()) {
            return fail("No world is open: open one with `open_world`, or shoot the `window`");
        }

        shot->maxWidth =
            static_cast<int>(std::clamp(Mcp::numberArgument(arguments, "width", PICTURE_WIDTH), 64.0, 8192.0));
        shot->returnImage = Mcp::boolArgument(arguments, "image", true);
        if (const std::string file = Mcp::stringArgument(arguments, "file"); !file.empty()) {
            if (path_t(file).is_relative() && !hasProject(editor)) {
                return fail("file is an absolute path when no project is open");
            }
            shot->file = inProject(editor, file);
            if (shot->file.extension() != ".png") { return fail("file is a .png file"); }
        } else if (!shot->returnImage) {
            return fail("Nothing to answer with: image is false and there is no file");
        }
        shot->notBefore = nowSeconds() + std::clamp(Mcp::numberArgument(arguments, "wait", 0.0), 0.0, 30.0);
        if (hasProject(editor)) { shot->shownBefore = editor.viewports().live(); }
        return [&editor, target, shot]() { return step(editor, *target, *shot); };
    }

} // namespace

void addScreenshotTool(Mcp::Server &server, EditorLayer &editor) {
    const auto target = std::make_shared<WindowTarget>();
    server.addTool({
        "screenshot",
        "A picture of a viewport as the editor shows it, or of the whole editor window. `world`: the world through "
        "the editor camera, with the grid, the selection outline and the helper icons (place the camera with "
        "`camera`). `game`: the frame of the game through the main camera of the world, with the game UI — the "
        "running game in Play, a still frame in Edit. The world tab shows that view for the shot (the switch World | "
        "Game of the toolbar). `window`: the editor itself — its panels, tabs and dialogs with the viewport inside "
        "(the menu bar and the title of the system are not part of it). Takes a few frames.",
        R"({"type":"object","properties":{)"
        R"("view":{"type":"string","enum":["world","game","window","settings","export"],"description":"Default: game while playing, world while editing. settings, export: the second window of the editor (Settings, Export Game) while it is open."},)"
        R"("width":{"type":"integer","description":"The picture is scaled down to this width in pixels when the viewport is wider. Default 1280."},)"
        R"("wait":{"type":"number","description":"Seconds to wait before the shot: assets still loading, a moment of the game to reach. Default 0, at most 30."},)"
        R"("file":{"type":"string","description":"Also write the PNG to this file: an absolute path, or one relative to the project folder."},)"
        R"("image":{"type":"boolean","description":"Return the picture in the answer. Default true; false when the file is enough."}}})",
        [&editor, target](const Rain::Value &arguments) { return screenshot(editor, target, arguments); },
    });
}

} // namespace Panda::McpTools
