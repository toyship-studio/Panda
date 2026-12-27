#include "PandaUIGlfwOpenGL/Application.hpp"

#include <PandaUI/Core/Clipboard.hpp>
#include <PandaUI/Core/Theme.hpp>

#include <glad/glad.h>

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>

namespace PandaUI::GlfwOpenGL {

namespace {

    Application *s_application = nullptr;

    void *loadProc(const char *name) {
        return reinterpret_cast<void *>(glfwGetProcAddress(name));
    }

    void onError(int code, const char *description) {
        std::fprintf(stderr, "PandaUI GLFW: error %d: %s\n", code, description != nullptr ? description : "");
    }

    PointerButton toPointerButton(int button) {
        switch (button) {
            case GLFW_MOUSE_BUTTON_LEFT:
                return PointerButton::Left;
            case GLFW_MOUSE_BUTTON_RIGHT:
                return PointerButton::Right;
            case GLFW_MOUSE_BUTTON_MIDDLE:
                return PointerButton::Middle;
            default:
                return PointerButton::None;
        }
    }

    template<typename EventWithModifiers>
    void applyModifiers(EventWithModifiers &event, int mods) {
        event.isShiftDown = (mods & GLFW_MOD_SHIFT) != 0;
        event.isControlDown = (mods & GLFW_MOD_CONTROL) != 0;
        event.isAltDown = (mods & GLFW_MOD_ALT) != 0;
        event.isSuperDown = (mods & GLFW_MOD_SUPER) != 0;
    }

    // The modifiers of an event that carries none (a move of the pointer): asked of the keys.
    int modifiersOf(GLFWwindow *window) {
        const auto down = [window](int left, int right) {
            return glfwGetKey(window, left) == GLFW_PRESS || glfwGetKey(window, right) == GLFW_PRESS;
        };
        int mods = 0;
        if (down(GLFW_KEY_LEFT_SHIFT, GLFW_KEY_RIGHT_SHIFT)) { mods |= GLFW_MOD_SHIFT; }
        if (down(GLFW_KEY_LEFT_CONTROL, GLFW_KEY_RIGHT_CONTROL)) { mods |= GLFW_MOD_CONTROL; }
        if (down(GLFW_KEY_LEFT_ALT, GLFW_KEY_RIGHT_ALT)) { mods |= GLFW_MOD_ALT; }
        if (down(GLFW_KEY_LEFT_SUPER, GLFW_KEY_RIGHT_SUPER)) { mods |= GLFW_MOD_SUPER; }
        return mods;
    }

    int cursorShape(Cursor cursor) {
        switch (cursor) {
            case Cursor::IBeam:
                return GLFW_IBEAM_CURSOR;
            case Cursor::Crosshair:
                return GLFW_CROSSHAIR_CURSOR;
            case Cursor::PointingHand:
                return GLFW_POINTING_HAND_CURSOR;
            case Cursor::ResizeEW:
                return GLFW_RESIZE_EW_CURSOR;
            case Cursor::ResizeNS:
                return GLFW_RESIZE_NS_CURSOR;
            case Cursor::ResizeNESW:
                return GLFW_RESIZE_NESW_CURSOR;
            case Cursor::ResizeNWSE:
                return GLFW_RESIZE_NWSE_CURSOR;
            case Cursor::ResizeAll:
                return GLFW_RESIZE_ALL_CURSOR;
            case Cursor::NotAllowed:
                return GLFW_NOT_ALLOWED_CURSOR;
            case Cursor::Inherit:
            case Cursor::Arrow:
                return GLFW_ARROW_CURSOR;
        }
        return GLFW_ARROW_CURSOR;
    }

    constexpr size_t CURSOR_COUNT = static_cast<size_t>(Cursor::NotAllowed) + 1;

} // namespace

struct Application::WindowState {
    WindowHandle handle = 0;
    GLFWwindow *window = nullptr;
    Context context;
    // The window as it was last given to the context: its framebuffer in pixels, the pixels of a
    // point, and the pixels of a screen coordinate (the unit GLFW reports the pointer in).
    int pixelWidth = 0;
    int pixelHeight = 0;
    Size scale = Size(1.f, 1.f);
    Size coordinate = Size(1.f, 1.f);
    Point pointer;
    bool hasPointer = false;
    Cursor cursor = Cursor::Arrow; // the one the window shows now
    bool stale = true;             // needs a frame although nothing of its UI changed (a resize, an exposure)
    bool closing = false;          // closed while events ran: gone at the next frame
};

Application::Application() = default;

Application::~Application() {
    shutdown();
}

bool Application::init(const Options &options) {
    if (s_application != nullptr) {
        std::fprintf(stderr, "PandaUI GLFW: an application is running already\n");
        return false;
    }
    m_options = options;
    glfwSetErrorCallback(onError);
    // An application nobody sees takes no place in the Dock and no menu bar on macOS, and does not
    // come to the front.
    glfwInitHint(GLFW_COCOA_MENUBAR, options.visible ? GLFW_TRUE : GLFW_FALSE);
    if (glfwInit() != GLFW_TRUE) { return false; }
    m_glfw = true;
    s_application = this;
    WindowState *main = open(options.title, options.width, options.height, 0, 0, false, options.visible);
    if (main == nullptr) {
        shutdown();
        return false;
    }
    glfwMakeContextCurrent(main->window);
    glfwSwapInterval(options.vsync ? 1 : 0);
    if (!m_renderer.init(loadProc)) {
        shutdown();
        return false;
    }
    m_cursors.assign(CURSOR_COUNT, nullptr);
    setWindowHost(this);
    setClipboardHooks({
        []() -> std::string {
            const char *text = glfwGetClipboardString(nullptr);
            return text != nullptr ? std::string(text) : std::string();
        },
        [](std::string_view text) { glfwSetClipboardString(nullptr, std::string(text).c_str()); },
    });
    return true;
}

void Application::shutdown() {
    if (!m_glfw) { return; }
    setClipboardHooks({});
    clearWindowHost();
    // The views go first — they hold handles of textures —, then the textures and the programs,
    // while a context is still there, then the windows.
    if (!m_windows.empty()) { glfwMakeContextCurrent(m_windows.front()->window); }
    for (auto &window : m_windows) { window->context.setRootView(nullptr); }
    m_fonts.clear();
    m_renderer.shutdown();
    for (auto it = m_windows.rbegin(); it != m_windows.rend(); ++it) { glfwDestroyWindow((*it)->window); }
    m_windows.clear();
    m_closing.clear();
    for (GLFWcursor *cursor : m_cursors) {
        if (cursor != nullptr) { glfwDestroyCursor(cursor); }
    }
    m_cursors.clear();
    glfwTerminate();
    m_glfw = false;
    m_quit = false;
    if (s_application == this) { s_application = nullptr; }
}

GLFWwindow *Application::mainWindow() const {
    return m_windows.empty() ? nullptr : m_windows.front()->window;
}

Application::WindowState *Application::open(const char *title, int width, int height, int x, int y, bool positioned, bool visible) {
    glfwDefaultWindowHints();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE); // macOS gives a core context no other way
    glfwWindowHint(GLFW_SCALE_TO_MONITOR, GLFW_TRUE);      // the size is in points where the system counts pixels
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);              // shown when it is placed and has its first frame
    // Every window shares with the first: the textures, the buffers and the programs of the
    // renderer are the same objects in all of them.
    GLFWwindow *share = m_windows.empty() ? nullptr : m_windows.front()->window;
    GLFWwindow *window = glfwCreateWindow(std::max(width, 1), std::max(height, 1), title != nullptr ? title : "", nullptr, share);
    if (window == nullptr) { return nullptr; }
    // Wayland leaves the place of a window to the compositor.
    if (positioned && glfwGetPlatform() != GLFW_PLATFORM_WAYLAND) { glfwSetWindowPos(window, x, y); }

    auto state = std::make_unique<WindowState>();
    state->handle = m_nextHandle++;
    state->window = window;
    glfwSetWindowUserPointer(window, this);
    glfwSetCursorPosCallback(window, onCursorPosition);
    glfwSetMouseButtonCallback(window, onMouseButton);
    glfwSetScrollCallback(window, onScroll);
    glfwSetKeyCallback(window, onKey);
    glfwSetCharCallback(window, onCharacter);
    glfwSetDropCallback(window, onDrop);
    glfwSetFramebufferSizeCallback(window, onResize);
    glfwSetWindowContentScaleCallback(window, onContentScale);
    glfwSetWindowRefreshCallback(window, onRefresh);
    glfwSetWindowCloseCallback(window, onClose);

    WindowState *result = state.get();
    m_windows.push_back(std::move(state));
    bindFonts(result->context);
    syncViewport(*result);
    if (share != nullptr) {
        // One window paces the loop by the display; the others must not each wait for it too.
        GLFWwindow *current = glfwGetCurrentContext();
        glfwMakeContextCurrent(window);
        glfwSwapInterval(0);
        glfwMakeContextCurrent(current);
    }
    if (visible) { glfwShowWindow(window); }
    return result;
}

Application::WindowState *Application::find(WindowHandle handle) const {
    for (const auto &window : m_windows) {
        if (window->handle == handle) { return window.get(); }
    }
    return nullptr;
}

Application::WindowState *Application::find(GLFWwindow *window) const {
    for (const auto &state : m_windows) {
        if (state->window == window) { return state.get(); }
    }
    return nullptr;
}

void Application::close(WindowState &window) {
    GLFWwindow *native = window.window;
    const auto it = std::find_if(m_windows.begin(), m_windows.end(), [&](const auto &state) { return state.get() == &window; });
    if (it == m_windows.end()) { return; }
    // The views of the window die with a context current: they may release textures.
    glfwMakeContextCurrent(m_windows.front()->window);
    m_windows.erase(it);
    glfwDestroyWindow(native);
}

void Application::syncViewport(WindowState &window) {
    int pixelWidth = 0, pixelHeight = 0, width = 0, height = 0;
    glfwGetFramebufferSize(window.window, &pixelWidth, &pixelHeight);
    glfwGetWindowSize(window.window, &width, &height);
    float scaleX = 1.f, scaleY = 1.f;
    glfwGetWindowContentScale(window.window, &scaleX, &scaleY);
    if (scaleX <= 0.f) { scaleX = 1.f; }
    if (scaleY <= 0.f) { scaleY = 1.f; }
    window.coordinate = Size(width > 0 ? static_cast<float>(pixelWidth) / static_cast<float>(width) : 1.f,
                             height > 0 ? static_cast<float>(pixelHeight) / static_cast<float>(height) : 1.f);
    if (pixelWidth == window.pixelWidth && pixelHeight == window.pixelHeight && scaleX == window.scale.width &&
        scaleY == window.scale.height) {
        return;
    }
    window.pixelWidth = pixelWidth;
    window.pixelHeight = pixelHeight;
    window.scale = Size(scaleX, scaleY);
    // A window made small to nothing (minimized) keeps the size its UI was last laid out at.
    if (pixelWidth <= 0 || pixelHeight <= 0) { return; }
    window.context.updateViewportSize(Size(static_cast<float>(pixelWidth) / scaleX, static_cast<float>(pixelHeight) / scaleY), window.scale);
    window.context.setNeedsRedraw();
    window.stale = true;
}

Point Application::toPoints(const WindowState &window, double x, double y) const {
    return Point(static_cast<float>(x) * window.coordinate.width / window.scale.width,
                 static_cast<float>(y) * window.coordinate.height / window.scale.height);
}

// Where the pointer is: a press and the wheel carry no position of their own, and may come before
// the pointer ever moved over the window.
Point Application::pointerOf(WindowState &window) const {
    if (!window.hasPointer) {
        double x = 0.0, y = 0.0;
        glfwGetCursorPos(window.window, &x, &y);
        window.pointer = toPoints(window, x, y);
        window.hasPointer = true;
    }
    return window.pointer;
}

void Application::bindFonts(Context &context) {
    for (const FontFace &face : m_fonts) { context.setFontAtlas(face.atlas, face.weight, face.family); }
}

bool Application::loadFont(const std::filesystem::path &file, FontWeight weight, FontFamily family, float pixelSize) {
    std::ifstream stream(file, std::ios::binary);
    if (!stream) { return false; }
    const std::vector<char> bytes((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
    if (bytes.empty()) { return false; }
    return loadFontFromMemory(bytes.data(), static_cast<uint32_t>(bytes.size()), weight, family, pixelSize);
}

bool Application::loadFontFromMemory(const void *data, uint32_t size, FontWeight weight, FontFamily family, float pixelSize) {
    if (!m_renderer.isInitialized() || data == nullptr || size == 0) { return false; }
    glfwMakeContextCurrent(m_windows.front()->window);
    std::shared_ptr<FontAtlas> atlas = FontAtlas::createFromMemory(data, size, pixelSize, Renderer::createFontAtlasTexture, &m_renderer);
    if (!atlas) { return false; }
    const auto *bytes = static_cast<const unsigned char *>(data);
    const auto kept = std::make_shared<const std::vector<unsigned char>>(bytes, bytes + size);
    atlas->setSource([kept] { return kept; }, Renderer::createFontAtlasTexture, &m_renderer);
    // What a face lacks (a serif without the check mark) is drawn with the base face.
    const bool base = weight == FontWeight::Regular && family == FontFamily::Sans;
    if (!base) {
        for (const FontFace &face : m_fonts) {
            if (face.weight == FontWeight::Regular && face.family == FontFamily::Sans) { atlas->setFallback(face.atlas); }
        }
    }
    std::erase_if(m_fonts, [&](const FontFace &face) { return face.weight == weight && face.family == family; });
    m_fonts.push_back({atlas, weight, family});
    for (auto &window : m_windows) {
        window->context.setFontAtlas(atlas, weight, family);
        window->context.fontsChanged();
    }
    return true;
}

GLFWcursor *Application::cursorFor(Cursor cursor) {
    const size_t index = static_cast<size_t>(cursor);
    if (index >= m_cursors.size() || cursor == Cursor::Arrow || cursor == Cursor::Inherit) { return nullptr; } // the arrow of the system
    if (m_cursors[index] == nullptr) { m_cursors[index] = glfwCreateStandardCursor(cursorShape(cursor)); }
    return m_cursors[index]; // null where the system has no such shape: the arrow
}

void Application::updateCursor(WindowState &window) {
    Cursor cursor = window.context.getCurrentCursor();
    if (cursor == Cursor::Inherit) { cursor = Cursor::Arrow; }
    if (cursor == window.cursor) { return; }
    window.cursor = cursor;
    glfwSetCursor(window.window, cursorFor(cursor)); // GLFW keeps it for the window and puts it back itself
}

void Application::drawContents(WindowState &window) {
    const Color background = Theme::current().windowBackground;
    glViewport(0, 0, window.pixelWidth, window.pixelHeight);
    glDisable(GL_SCISSOR_TEST);
    glClearColor(background.r, background.g, background.b, 1.f);
    glClear(GL_COLOR_BUFFER_BIT);
    m_renderer.render(window.context.getDrawList());
}

void Application::draw(WindowState &window) {
    if (window.pixelWidth <= 0 || window.pixelHeight <= 0) { return; }
    glfwMakeContextCurrent(window.window);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    drawContents(window);
    glfwSwapBuffers(window.window);
    window.stale = false;
}

bool Application::frame(double deltaTime) {
    if (m_windows.empty()) { return false; }
    // The windows closed while their events ran: at a point where none of their code is running.
    if (!m_closing.empty()) {
        std::vector<WindowHandle> closing;
        closing.swap(m_closing);
        for (WindowHandle handle : closing) {
            WindowState *window = find(handle);
            if (window != nullptr && window != m_windows.front().get()) { close(*window); }
        }
    }
    if (m_quit || glfwWindowShouldClose(m_windows.front()->window) == GLFW_TRUE) { return false; }
    // By index: a view may open a window while its context updates.
    for (size_t i = 0; i < m_windows.size(); ++i) {
        WindowState &window = *m_windows[i];
        if (window.closing) { continue; }
        syncViewport(window);
        const bool changed = window.context.update(deltaTime);
        if (changed || window.stale) { draw(window); }
        // What is under a pointer that stands still may have changed (a scroll, a popup).
        updateCursor(window);
    }
    // The code of the application runs with the first context current, whatever was drawn last:
    // a texture it makes belongs to the share group all the same.
    glfwMakeContextCurrent(m_windows.front()->window);
    return true;
}

int Application::run() {
    double last = glfwGetTime();
    while (true) {
        // Events are waited for up to a frame, not polled in a spin: an animation gets its sixty
        // steps a second, and a UI where nothing moves is stepped and not drawn.
        glfwWaitEventsTimeout(1.0 / 60.0);
        const double now = glfwGetTime();
        if (!frame(now - last)) { break; }
        last = now;
    }
    return 0;
}

void Application::quit() {
    m_quit = true;
    glfwPostEmptyEvent();
}

Application::Picture Application::capture(WindowHandle handle) {
    Picture picture;
    WindowState *window = handle != 0 ? find(handle) : (m_windows.empty() ? nullptr : m_windows.front().get());
    if (window == nullptr || window->pixelWidth <= 0 || window->pixelHeight <= 0) { return picture; }
    glfwMakeContextCurrent(window->window);
    // Into a texture of its own: the framebuffer of a window that is hidden or covered holds
    // nothing to read.
    GLuint texture = 0, framebuffer = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, window->pixelWidth, window->pixelHeight, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, 0);
    glGenFramebuffers(1, &framebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE) {
        drawContents(*window);
        std::vector<uint8_t> bottomUp(static_cast<size_t>(window->pixelWidth) * static_cast<size_t>(window->pixelHeight) * 4);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, window->pixelWidth, window->pixelHeight, GL_RGBA, GL_UNSIGNED_BYTE, bottomUp.data());
        picture.width = window->pixelWidth;
        picture.height = window->pixelHeight;
        picture.rgba.resize(bottomUp.size());
        const size_t row = static_cast<size_t>(picture.width) * 4;
        for (int y = 0; y < picture.height; ++y) {
            std::memcpy(picture.rgba.data() + static_cast<size_t>(y) * row,
                        bottomUp.data() + static_cast<size_t>(picture.height - 1 - y) * row, row);
        }
        // Nothing is seen through a window: what the blending left in the alpha is not of the picture.
        for (size_t alpha = 3; alpha < picture.rgba.size(); alpha += 4) { picture.rgba[alpha] = 255; }
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &framebuffer);
    glDeleteTextures(1, &texture);
    glfwMakeContextCurrent(m_windows.front()->window);
    return picture;
}

WindowHandle Application::getMainWindow() {
    return m_windows.empty() ? 0 : m_windows.front()->handle;
}

WindowHandle Application::createWindow(const WindowCreateInfo &info) {
    if (m_windows.empty()) { return 0; }
    WindowState *window = open(info.title, static_cast<int>(info.width), static_cast<int>(info.height), static_cast<int>(info.x),
                               static_cast<int>(info.y), true, m_options.visible);
    return window != nullptr ? window->handle : 0;
}

void Application::destroyWindow(WindowHandle handle) {
    WindowState *window = find(handle);
    if (window == nullptr || window->closing) { return; }
    if (window == m_windows.front().get()) {
        quit(); // the first window is the application
        return;
    }
    window->closing = true;
    glfwHideWindow(window->window);
    m_closing.push_back(handle);
    glfwPostEmptyEvent();
}

bool Application::isWindowValid(WindowHandle handle) {
    const WindowState *window = find(handle);
    return window != nullptr && !window->closing;
}

Context *Application::getWindowContext(WindowHandle handle) {
    WindowState *window = find(handle);
    return window != nullptr ? &window->context : nullptr;
}

// What a window reports, as PandaUI events of its context.

void Application::onCursorPosition(GLFWwindow *native, double x, double y) {
    auto *application = static_cast<Application *>(glfwGetWindowUserPointer(native));
    WindowState *window = application != nullptr ? application->find(native) : nullptr;
    if (window == nullptr || window->closing) { return; }
    const Point position = application->toPoints(*window, x, y);
    PointerEvent event;
    event.timestamp = glfwGetTime(); // GLFW does not hand over the moment of the system
    event.type = PointerType::Mouse;
    event.position = position;
    event.delta = window->hasPointer ? Point(position.x - window->pointer.x, position.y - window->pointer.y) : Point();
    applyModifiers(event, modifiersOf(native));
    window->pointer = position;
    window->hasPointer = true;
    window->context.handlePointerMove(event);
    application->updateCursor(*window);
}

void Application::onMouseButton(GLFWwindow *native, int button, int action, int mods) {
    auto *application = static_cast<Application *>(glfwGetWindowUserPointer(native));
    WindowState *window = application != nullptr ? application->find(native) : nullptr;
    if (window == nullptr || window->closing) { return; }
    PointerEvent event;
    event.timestamp = glfwGetTime(); // GLFW does not hand over the moment of the system
    event.type = PointerType::Mouse;
    event.button = toPointerButton(button);
    event.position = application->pointerOf(*window);
    applyModifiers(event, mods);
    if (event.button == PointerButton::None) { return; } // the buttons past the third are not PandaUI's
    if (action == GLFW_PRESS) {
        window->context.handlePointerDown(event);
    } else {
        window->context.handlePointerUp(event);
    }
    application->updateCursor(*window);
}

void Application::onScroll(GLFWwindow *native, double x, double y) {
    auto *application = static_cast<Application *>(glfwGetWindowUserPointer(native));
    WindowState *window = application != nullptr ? application->find(native) : nullptr;
    if (window == nullptr || window->closing) { return; }
#if defined(__APPLE__)
    // GLFW hands over a tenth of the points a trackpad or a Magic Mouse scrolled by; PandaUI
    // counts a wheel in lines of 42 points. A quarter of what arrives moves the content with the
    // fingers, as the lists of the system do.
    x *= 0.25;
    y *= 0.25;
#endif
    ScrollEvent event;
    event.timestamp = glfwGetTime();
    event.position = application->pointerOf(*window);
    event.delta = Point(static_cast<float>(x), static_cast<float>(y));
    window->context.handleScroll(event);
}

void Application::onKey(GLFWwindow *native, int key, int, int action, int mods) {
    auto *application = static_cast<Application *>(glfwGetWindowUserPointer(native));
    WindowState *window = application != nullptr ? application->find(native) : nullptr;
    if (window == nullptr || window->closing || key == GLFW_KEY_UNKNOWN) { return; }
    KeyEvent event;
    event.key = static_cast<Key>(key); // the key codes of PandaUI are the key codes of GLFW
    applyModifiers(event, mods);
    if (action == GLFW_RELEASE) {
        window->context.handleKeyUp(event);
    } else {
        window->context.handleKeyDown(event); // a press, and its repeats while the key is held
    }
}

void Application::onCharacter(GLFWwindow *native, unsigned int codepoint) {
    auto *application = static_cast<Application *>(glfwGetWindowUserPointer(native));
    WindowState *window = application != nullptr ? application->find(native) : nullptr;
    if (window == nullptr || window->closing) { return; }
    TextInputEvent event;
    event.codepoint = codepoint;
    window->context.handleTextInput(event);
}

void Application::onDrop(GLFWwindow *native, int count, const char **paths) {
    auto *application = static_cast<Application *>(glfwGetWindowUserPointer(native));
    WindowState *window = application != nullptr ? application->find(native) : nullptr;
    if (window == nullptr || window->closing || count <= 0) { return; }
    double x = 0.0, y = 0.0;
    glfwGetCursorPos(native, &x, &y);
    std::vector<std::string> files;
    files.reserve(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i) { files.emplace_back(paths[i]); }
    window->context.dropFiles(std::move(files), application->toPoints(*window, x, y));
}

void Application::onResize(GLFWwindow *native, int, int) {
    auto *application = static_cast<Application *>(glfwGetWindowUserPointer(native));
    WindowState *window = application != nullptr ? application->find(native) : nullptr;
    if (window != nullptr && !window->closing) { application->syncViewport(*window); }
}

void Application::onContentScale(GLFWwindow *native, float, float) {
    onResize(native, 0, 0);
}

void Application::onRefresh(GLFWwindow *native) {
    // The system asks for the contents — while a window is dragged by its edge the loop of the
    // application does not turn, and the window is laid out and drawn from here.
    auto *application = static_cast<Application *>(glfwGetWindowUserPointer(native));
    WindowState *window = application != nullptr ? application->find(native) : nullptr;
    if (window == nullptr || window->closing || !application->m_renderer.isInitialized()) { return; }
    application->syncViewport(*window);
    window->context.update(0.0);
    application->draw(*window);
    glfwMakeContextCurrent(application->m_windows.front()->window);
}

void Application::onClose(GLFWwindow *native) {
    auto *application = static_cast<Application *>(glfwGetWindowUserPointer(native));
    WindowState *window = application != nullptr ? application->find(native) : nullptr;
    if (window == nullptr) { return; }
    if (window == application->m_windows.front().get()) { return; } // the loop sees the flag of the window
    glfwSetWindowShouldClose(native, GLFW_FALSE);
    application->destroyWindow(window->handle);
}

} // namespace PandaUI::GlfwOpenGL
