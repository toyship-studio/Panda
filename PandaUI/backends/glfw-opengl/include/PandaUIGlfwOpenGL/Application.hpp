#pragma once

#include "PandaUIGlfwOpenGL/Renderer.hpp"

#include <PandaUI/Runtime/Context.hpp>
#include <PandaUI/Runtime/Window.hpp>

#include <cstdint>
#include <filesystem>
#include <memory>
#include <vector>

struct GLFWwindow;
struct GLFWcursor;

namespace PandaUI::GlfwOpenGL {

// A PandaUI application on GLFW and OpenGL 3.3: the windows — each with a PandaUI::Context of its
// own, all of one share group so one Renderer draws them —, their events as PandaUI events, the
// cursor, the clipboard, the fonts, and the loop. It is the WindowHost of PandaUI:
// PandaUI::Window::main() is its first window and PandaUI::Window::create() opens another.
//
//     PandaUI::GlfwOpenGL::Application app;
//     if (!app.init({"My tool", 1280, 800})) { return 1; }
//     app.loadFont("fonts/Inter-Regular.ttf");
//     PandaUI::Window::main().setRootView(std::make_shared<MyView>());
//     return app.run();
//
// One per process, on the main thread.
class Application final : public WindowHost {
public:
    struct Options {
        const char *title = "PandaUI";
        int width = 1280; // in points: a display of a higher density gets as many pixels more
        int height = 800;
        bool visible = true; // false — a window nobody sees, drawn all the same (a test, a picture)
        bool vsync = true;
    };

    Application();
    ~Application() override;
    Application(const Application &) = delete;
    Application &operator=(const Application &) = delete;

    // Starts GLFW, opens the main window and makes the renderer. false — why not is on stderr.
    bool init(const Options &options);
    void shutdown();

    Renderer &renderer() {
        return m_renderer;
    }
    GLFWwindow *mainWindow() const;

    // A face for every context of the application, the windows opened later too: `family` and
    // `weight` are what the views ask for (Sans Regular is the base every other pair falls back
    // to). The atlas is rasterized at `pixelSize` and scaled to the size of a text; 40 keeps a
    // text of 16 points sharp on a display of double density. false — the file cannot be read or
    // is not a font the rasterizer takes.
    bool loadFont(const std::filesystem::path &file, FontWeight weight = FontWeight::Regular, FontFamily family = FontFamily::Sans,
                  float pixelSize = 40.f);
    bool loadFontFromMemory(const void *data, uint32_t size, FontWeight weight = FontWeight::Regular,
                            FontFamily family = FontFamily::Sans, float pixelSize = 40.f);

    // The loop: events, the contexts, a frame of every window whose UI changed — a window where
    // nothing changed is not drawn again. Ends when the main window is closed (or `quit`).
    int run();
    void quit();
    // One turn of the loop without the wait for events, for an application with a loop of its
    // own (it calls glfwPollEvents or glfwWaitEvents itself): `deltaTime` in seconds. false — the
    // main window was closed.
    bool frame(double deltaTime);

    // The pixels of the UI of a window (the main one by default) as they are drawn now: RGBA8,
    // the top row first. For a test or a picture taken by a program; the window may be hidden.
    struct Picture {
        int width = 0;
        int height = 0;
        std::vector<uint8_t> rgba;
    };
    Picture capture(WindowHandle window = 0);

    // WindowHost
    WindowHandle getMainWindow() override;
    WindowHandle createWindow(const WindowCreateInfo &info) override;
    void destroyWindow(WindowHandle handle) override;
    bool isWindowValid(WindowHandle handle) override;
    Context *getWindowContext(WindowHandle handle) override;

private:
    struct WindowState;
    struct FontFace {
        std::shared_ptr<FontAtlas> atlas;
        FontWeight weight = FontWeight::Regular;
        FontFamily family = FontFamily::Sans;
    };

    WindowState *open(const char *title, int width, int height, int x, int y, bool positioned, bool visible);
    WindowState *find(WindowHandle handle) const;
    WindowState *find(GLFWwindow *window) const;
    void close(WindowState &window);
    void syncViewport(WindowState &window);
    void draw(WindowState &window);
    void drawContents(WindowState &window);
    void bindFonts(Context &context);
    void updateCursor(WindowState &window);
    Point toPoints(const WindowState &window, double x, double y) const;
    Point pointerOf(WindowState &window) const;
    GLFWcursor *cursorFor(Cursor cursor);

    static void onCursorPosition(GLFWwindow *window, double x, double y);
    static void onMouseButton(GLFWwindow *window, int button, int action, int mods);
    static void onScroll(GLFWwindow *window, double x, double y);
    static void onKey(GLFWwindow *window, int key, int scancode, int action, int mods);
    static void onCharacter(GLFWwindow *window, unsigned int codepoint);
    static void onDrop(GLFWwindow *window, int count, const char **paths);
    static void onResize(GLFWwindow *window, int width, int height);
    static void onContentScale(GLFWwindow *window, float x, float y);
    static void onRefresh(GLFWwindow *window);
    static void onClose(GLFWwindow *window);

    Options m_options;
    Renderer m_renderer;
    std::vector<std::unique_ptr<WindowState>> m_windows; // the first one is the main window
    std::vector<WindowHandle> m_closing;                 // closed while their events ran: gone at the next frame
    std::vector<FontFace> m_fonts;
    std::vector<GLFWcursor *> m_cursors; // by PandaUI::Cursor, made when first shown
    WindowHandle m_nextHandle = 1;
    bool m_glfw = false;
    bool m_quit = false;
};

} // namespace PandaUI::GlfwOpenGL
