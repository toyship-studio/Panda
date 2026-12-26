#pragma once

#include "Bamboo/UI/Platform.hpp"

#include <PandaUI/PandaUI.hpp>

#include <map>
#include <memory>
#include <unordered_map>
#include <vector>

namespace Bamboo::UI {

// Registry of the SDK's UI windows: owns the per-window Contexts, their lifecycle and the font
// cache, and acts as PandaUI::WindowHost. Delegates all platform operations to Platform.
class WindowRegistry final : public PandaUI::WindowHost {
public:
    explicit WindowRegistry(Platform &platform);

    // PandaUI::WindowHost
    PandaUI::WindowHandle getMainWindow() override;
    PandaUI::WindowHandle createWindow(const PandaUI::WindowCreateInfo &info) override;
    void destroyWindow(PandaUI::WindowHandle handle) override;
    bool isWindowValid(PandaUI::WindowHandle handle) override;
    PandaUI::Context *getWindowContext(PandaUI::WindowHandle handle) override;

    bool isClosePending(PandaUI::WindowHandle handle) const;
    bool ownsNativeWindow(PandaUI::WindowHandle handle) const;
    void requestCloseWindow(PandaUI::WindowHandle handle);
    void windowClosed(PandaUI::WindowHandle handle);
    void reset();
    std::vector<PandaUI::WindowHandle> snapshotHandles() const;
    // Fonts registered by the script (Bamboo::UI::registerFont): one face per family, one atlas
    // shared by every window — the ones that exist and the ones created later. Characters the face
    // lacks come from the default font.
    bool registerFont(PandaUI::FontFamily family, std::vector<unsigned char> data);
    bool hasFont(PandaUI::FontFamily family) const;

    // RAII dispatch scope: inside it window closing is deferred so as not to break the
    // iteration/context during event processing, and is flushed on exit.
    class DispatchScope final {
    public:
        explicit DispatchScope(WindowRegistry &registry);
        ~DispatchScope();
        DispatchScope(const DispatchScope &) = delete;
        DispatchScope &operator=(const DispatchScope &) = delete;

    private:
        WindowRegistry &m_registry;
    };

private:
    struct WindowState {
        WindowState(PandaUI::WindowHandle handle, bool ownsNativeWindow)
            : handle(handle)
            , ownsNativeWindow(ownsNativeWindow) {}

        PandaUI::WindowHandle handle = 0;
        PandaUI::Context context;
        bool ownsNativeWindow = false;
    };

    WindowState *findWindow(PandaUI::WindowHandle handle);
    WindowState &ensureWindow(PandaUI::WindowHandle handle, bool ownsNativeWindow);
    void closeWindowNow(PandaUI::WindowHandle handle);
    void flushPendingCloseWindows();
    void syncViewport(WindowState &state);
    std::shared_ptr<PandaUI::FontAtlas> getDefaultFont(float pixelSize, PandaUI::FontWeight weight = PandaUI::FontWeight::Regular);
    static PandaUI::TextureHandle fontAtlasTextureThunk(void *userData, const PandaUI::FontAtlas::AtlasData &atlas);
    void freeTextures(const PandaUI::FontAtlas &font);

    Platform &m_platform;
    std::unordered_map<PandaUI::WindowHandle, std::unique_ptr<WindowState>> m_windows;
    std::map<std::pair<float, int>, std::shared_ptr<PandaUI::FontAtlas>> m_defaultFonts; // by pixel size and weight
    std::unordered_map<uint32_t, std::shared_ptr<PandaUI::FontAtlas>> m_scriptFonts; // by family id
    std::vector<PandaUI::WindowHandle> m_pendingCloseWindows;
    int m_dispatchDepth = 0;
};

} // namespace Bamboo::UI
