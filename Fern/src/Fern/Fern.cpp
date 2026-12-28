#include "Fern/Fern.hpp"
#include "Fern/Platform/PlatformSystem.hpp"

#include <Foundation/PlatformDetection.hpp>

#if defined(PLATFORM_WINDOWS)
#    include "Platform/System/Win32_System/Win32_System.hpp"
#elif defined(PLATFORM_LINUX)
#    include "Platform/System/GLFW_System/GLFW_System.hpp"
#elif defined(PLATFORM_MACOS)
#    include "Platform/System/OSX_System/OSX_System.hpp"
#elif defined(PLATFORM_IOS)
#    include "Platform/System/IOS_System/IOS_System.hpp"
#endif

namespace Fern {

static PlatformSystem *s_system = nullptr;
static std::filesystem::path s_staticResourcesPath; // of the application; empty — the one of the system
static FrameCallback s_frameCallback = nullptr;
static EventsCallback s_eventsCallback = nullptr;
static void *s_frameCallbackUserData = nullptr;

void initialize() {
    PND_ASSERT(s_system == nullptr, "FERN ALREADY INITIALIZED");
#if defined(PLATFORM_WINDOWS)
    s_system = F_NEW(Foundation::getAllocator(), Win32_System);
#elif defined(PLATFORM_LINUX)
    s_system = F_NEW(Foundation::getAllocator(), GLFW_System);
#elif defined(PLATFORM_MACOS)
    s_system = F_NEW(Foundation::getAllocator(), OSX_System);
#elif defined(PLATFORM_IOS)
    s_system = F_NEW(Foundation::getAllocator(), IOS_System);
#else
#    error "Unknown platform"
#endif
}

void terminate() {
    PND_ASSERT(s_system != nullptr, "FERN IS NOT INITIALIZED");
    F_DELETE(Foundation::getAllocator(), s_system);
    s_system = nullptr;
    s_staticResourcesPath.clear();
}

Window *createWindow(const char *title, Rect rect, WindowState state, WindowType windowType, WindowFlags flags) {
    return s_system->createWindow(title, rect, state, windowType, flags);
}

void disposeWindow(Window *window) {
    PND_ASSERT(s_system != nullptr, "FERN NOT INITIALIZED");
    s_system->disposeWindow(window);
}

void setApplicationIconLabel(const char *label) {
    PND_ASSERT(s_system != nullptr, "FERN NOT INITIALIZED");
    s_system->setApplicationIconLabel(label != nullptr ? label : "");
}

void showAlert(const char *title, const char *message) {
    PND_ASSERT(s_system != nullptr, "FERN NOT INITIALIZED");
    s_system->showAlert(title != nullptr ? title : "", message != nullptr ? message : "");
}

void playHaptic(Haptic haptic) {
    // A game may tap before Fern is up or after it is down (a headless check): nothing is felt then.
    if (s_system != nullptr) { s_system->playHaptic(haptic); }
}

void pollEvents() {
    PND_ASSERT(s_system != nullptr, "FERN NOT INITIALIZED");
    s_system->pollEvents();
}

void waitEvents(double timeoutSeconds) {
    PND_ASSERT(s_system != nullptr, "FERN NOT INITIALIZED");
    s_system->waitEvents(timeoutSeconds > 0.0 ? timeoutSeconds : 0.0);
}

void setFrameCallback(FrameCallback frame, EventsCallback events, void *userData) {
    s_frameCallback = frame;
    s_eventsCallback = events;
    s_frameCallbackUserData = userData;
}

void clearFrameCallback() {
    setFrameCallback(nullptr, nullptr, nullptr);
}

void dispatchFrame(double deltaTime) {
    if (!s_frameCallback) { return; }
    s_frameCallback(deltaTime, s_frameCallbackUserData);
}

void dispatchEvents() {
    if (s_eventsCallback) { s_eventsCallback(s_frameCallbackUserData); }
}

Vec2 getCursorPosition() {
    PND_ASSERT(s_system != nullptr, "FERN NOT INITIALIZED");
    return s_system->getCursorPosition();
}

const char *getClipboardText() {
    PND_ASSERT(s_system != nullptr, "FERN NOT INITIALIZED");
    return s_system->getClipboardText();
}

void setClipboardText(const char *text) {
    PND_ASSERT(s_system != nullptr, "FERN NOT INITIALIZED");
    s_system->setClipboardText(text);
}

void setCursorLocked(bool locked) {
    PND_ASSERT(s_system != nullptr, "FERN NOT INITIALIZED");
    s_system->setCursorLocked(locked);
}

bool isCursorLocked() {
    PND_ASSERT(s_system != nullptr, "FERN NOT INITIALIZED");
    return s_system->isCursorLocked();
}

void setCursor(Cursor cursor) {
    PND_ASSERT(s_system != nullptr, "FERN NOT INITIALIZED");
    s_system->setCursor(cursor);
}

EventQueue *getEventQueue() {
    PND_ASSERT(s_system != nullptr, "FERN NOT INITIALIZED");
    return s_system->getEventQueue();
}

const std::filesystem::path &getStaticResourcesPath() {
    PND_ASSERT(s_system != nullptr, "FERN NOT INITIALIZED");
    return s_staticResourcesPath.empty() ? s_system->getStaticResourcesPath() : s_staticResourcesPath;
}

void setStaticResourcesPath(const std::filesystem::path &path) {
    s_staticResourcesPath = path;
}

std::filesystem::path getPersistentDataPath(const char *appName) {
    return s_system->getPersistentDataPath(appName);
}

Foundation::StreamReaderI *createStaticResourceReader(const std::filesystem::path &path) {
    PND_ASSERT(s_system != nullptr, "FERN NOT INITIALIZED");
    return s_system->createStaticResourceReader(path);
}

void disposeResourceReader(Foundation::StreamReaderI *reader) {
    PND_ASSERT(s_system != nullptr, "FERN NOT INITIALIZED");
    s_system->disposeResourceReader(reader);
}

} // namespace Fern
