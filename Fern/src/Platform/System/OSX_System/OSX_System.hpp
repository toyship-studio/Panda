#pragma once

#include "Fern/Platform/PlatformSystem.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

class CocoaWindow;

namespace Fern {

class OSX_System final : public PlatformSystem {
public:
    OSX_System();
    ~OSX_System() override;
    Window *createWindow(
        const char *title,
        Rect rect,
        WindowState state,
        WindowType windowType,
        WindowFlags flags
    ) override;
    void disposeWindow(Window *window) override;
    void setApplicationIconLabel(const char *label) override;
    void showAlert(const char *title, const char *message) override;
    void pollEvents() override;
    void waitEvents(double timeoutSeconds) override;
    Vec2 getCursorPosition() const override;
    const char *getClipboardText() override;
    void setClipboardText(const char *text) override;
    void setCursorLocked(bool locked) override;
    bool isCursorLocked() override;
    void setCursor(Cursor cursor) override;
    uint64_t getMilliSeconds() const override;
    const std::filesystem::path &getStaticResourcesPath() override;
    std::filesystem::path getPersistentDataPath(const char *appName) override;
    Foundation::StreamReaderI *createStaticResourceReader(const std::filesystem::path &path) override;
    void disposeResourceReader(Foundation::StreamReaderI *reader) override;

private:
    bool m_isCursorLocked;
    std::filesystem::path m_staticResourcesPath;
    void *m_appDelegate;
    void *m_mainHelper;
    void *m_sharedGLContext;
    std::vector<CocoaWindow *> m_windows;
    std::string m_clipboardBuffer; // what getClipboardText returned last
};

} // namespace Fern
