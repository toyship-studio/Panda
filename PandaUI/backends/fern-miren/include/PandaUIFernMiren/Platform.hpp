#pragma once

#include <Fern/Window/Cursor.hpp>
#include <PandaUI/Core/Cursor.hpp>
#include <PandaUI/Core/Event.hpp>

namespace Fern {
struct Event;
class Window;
} // namespace Fern

namespace PandaUI {
class Context;
}

namespace PandaUI::FernMiren {

// PandaUI in the windows of Fern: the one translation of what a window reports — keys, text, the
// pointer, the wheel and the trackpad, touches — into PandaUI events, the cursor, the clipboard.
// PandaUI and Fern do not know each other; this is where they meet.

// The type and the payload of the PandaUI event a Fern event of `window` means; `origin` is
// where the UI begins inside the window (a UI drawn in a part of it; zero for a UI that fills
// the window). The window fields of the event (handle, size, scale, safe area) are the caller's
// to fill. false — the event means nothing to a UI.
bool translate(Fern::Event *event, Fern::Window &window, Point origin, Event &out);
Fern::Cursor toFernCursor(Cursor cursor);
// The copy and paste of PandaUI over the clipboard of the system. Once per process.
void bindSystemClipboard();

// A PandaUI context that lives in this process, in a window of its own: the size, the scale and
// the safe area of the window, its input and the cursor. A window that shows one context takes
// one of these; a context that lives elsewhere, or in a part of a window, is fed with
// `translate` by whoever holds it.
class Platform final {
public:
    ~Platform();

    void init(Fern::Window *window, Context &context);
    void shutdown();
    bool isInitialized() const {
        return m_context != nullptr;
    }
    // An event of the window into the context; true — a view consumed it. Events of other
    // windows are not this one's.
    bool handleEvent(Fern::Event *event);
    // The size, the scale and the safe area of the window into the context (after a resize;
    // once a frame for a window whose resize events are not routed here). What has not changed
    // costs nothing: the context lays out and redraws only for a value that is new to it.
    void syncViewport();

private:
    Fern::Window *m_window = nullptr;
    Context *m_context = nullptr;
};

} // namespace PandaUI::FernMiren
