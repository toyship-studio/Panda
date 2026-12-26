#pragma once

#include "PandaUI/Rendering/Font.hpp"
#include "PandaUI/Rendering/DrawList.hpp"
#include "PandaUI/Rendering/TextLayout.hpp" // FontWeight
#include "PandaUI/Rendering/UICamera.hpp"
#include "PandaUI/Core/Event.hpp"
#include "PandaUI/Core/TextInput.hpp"
#include "PandaUI/Core/View.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

namespace PandaUI {

class Animator;
class UIRenderer;
class DragSession;
class ModalManager;

class Context final {
public:
    Context();
    ~Context();

    /// Updates animations/layout and rebuilds the draw-list only if the UI has become
    /// "dirty". Returns true if a new frame was produced during this tick and the host must
    /// (re)submit the draw-list; false means that nothing has changed and the host
    /// may skip rendering this window — the previous frame stays on screen.
    bool update(double deltaTime);
    // The viewport of the context: its size in points with the pixels a point takes, and the edges
    // of it the device covers (the safe area). A host may say them every frame: a value the
    // context has already changes nothing, and each is taken on its own when it changes.
    void updateViewportSize(Size size, Size dpiScale = Size(1.f, 1.f));
    void setSafeAreaInsets(EdgeInsets insets);
    // Makes the frames the views have asked for, now and not at the next update. Inside
    // animate() the views go to them by its animation; inside withoutAnimation() they are there
    // at once (Core/Animation.hpp). A view that places something by hand when it is laid out
    // (View::layoutSubviews) asks for one more pass, which is made here as well.
    void layoutIfNeeded();
    // Something is still on its way, or an animate() waits to be told it is over: a host that
    // updates its window only when something happens goes on updating it.
    bool isAnimating() const;
    // Number of layout passes actually performed over the lifetime of the context: the per-frame delta
    // in the statistics catches "someone dirties the layout every frame" bugs.
    uint64_t layoutPassCount() const {
        return m_layoutPassCount;
    }
    /// Any view tells its context that the cached frame is stale.
    void setNeedsRedraw() {
        m_needsRedraw = true;
    }
    bool needsRedraw() const {
        return m_needsRedraw;
    }
    // The pointer and the scroll as the host has them: positions in the points of the window. The
    // views get them as they are; each asks for the place in its own coordinates
    // (PointerEvent::locationInView).
    bool handlePointerDown(PointerEvent event);
    bool handlePointerUp(PointerEvent event);
    bool handlePointerMove(PointerEvent event);
    bool handleScroll(ScrollEvent event);
    bool handleKeyDown(KeyEvent event);
    bool handleKeyUp(KeyEvent event);
    bool handleTextInput(TextInputEvent event);
    // Files dropped onto the window from the file manager: the nearest view from the one under the
    // point up that takes a payload of the type "files" with these paths (DragPayload::files)
    // performs the drop. false — none took them: what such a drop means is the application's.
    bool dropFiles(std::vector<std::string> paths, Point position);
    // An event of the window as a host delivers it (Core/Event.hpp): a resize takes the size, the
    // scale and the safe area of the event, an input event goes to its handler above. true — a
    // view consumed it.
    bool handleEvent(const Event &event);

    // Global handler for keys not consumed by the focus chain (or when there is no focus) — the basis for
    // accelerators / a hotkey manager. Called after dispatchKeyDown; returned true → consumed.
    void setUnhandledKeyDownHandler(std::function<bool(const KeyEvent &)> handler);

    void setFocusedView(View *view);
    // The caret of the focused text input (TextInput::caretRect) is scrolled into sight by every
    // scroll view above it, after the layout of this frame — the text may have grown a line. A
    // text field asks when its caret moves. The context asks by itself when a layout takes a caret
    // that was in sight out of it: the window got lower, a keyboard came up, what is above the
    // text grew. A caret the user scrolled away from stays where they left it.
    void revealCaret() {
        m_revealsCaret = true;
        m_needsRedraw = true;
    }
    // How far a finger moves, in points, before it is a drag and not a tap (the hysteresis of
    // UIKit's pan): a scroll view may take it then. Less, and a tap that wobbles would scroll.
    static constexpr float TOUCH_SLOP = 10.f;
    // How long a finger stands still, in seconds, before it is a long press (View::longPress).
    static constexpr double LONG_PRESS = 0.5;
    // The view the mouse is over and where the mouse was last seen. Until it has been seen — a
    // phone has none — it is over nothing: a finger does not hover.
    View *getHoveredView() const {
        return m_hoveredView;
    }
    Point getMousePosition() const {
        return m_mousePosition.value_or(Point());
    }
    // The next press starts a chain of its own (PointerEvent::clickCount): it is not the second
    // click of a double click, however soon after the last one it comes (input made by a program,
    // not by a hand).
    void forgetLastClick() {
        m_lastClickTime = -100.0;
        m_clickCount = 0;
    }
    View *getFocusedView() const {
        return m_focusedView;
    }
    // The view inside `root` — root itself or one in it — that had the keyboard focus last and is
    // still there; null when none had it. What a container gives the focus back to when its
    // content is shown again (TabView), so that coming back is coming back to the place.
    std::shared_ptr<View> lastFocusedInside(const View *root) const;
    // The view that has the focus as a text input (Core/TextInput.hpp); null when it takes no
    // text, or when nothing has the focus. Typing goes there.
    TextInput *focusedTextInput() const;
    bool focusNextView();
    bool focusPreviousView();
    // Pixels of the display per point (2 on a Retina display): what draws into a texture of its
    // own takes the size of its target from it.
    Size getDpiScale() const {
        return m_dpiScale;
    }
    Size getViewportSize() const {
        return m_viewportSize;
    }
    EdgeInsets getSafeAreaInsets() const {
        return m_safeAreaInsets;
    }
    Cursor getCurrentCursor() const;
    template<typename T, typename... Args>
    std::shared_ptr<T> makeView(Args &&...args) {
        return std::make_shared<T>(std::forward<Args>(args)...);
    }

    std::shared_ptr<View> getRootView() const {
        return m_rootView;
    }

    // An overlay: drawn on top of root and hit-tested first (popup / menu / tooltip).
    // Removal is deferred — it is safe to call from an event handler of the overlay itself.
    void addOverlay(std::shared_ptr<View> overlay);
    void requestRemoveOverlay(View *overlay);
    // Overlays lying above the given one (bottom to top): a modal removes its popups when it closes.
    std::vector<View *> overlaysAbove(View *overlay) const;
    // Everything the window shows, the lowest first (the subviews of a UIWindow): the root view,
    // the overlays (popups, menus, modals), the passive overlays (the tooltip, the caption of a
    // drag). What lies higher takes the pointer first; a passive overlay takes none.
    std::vector<View *> subviews() const;
    // The view a press at the point reaches: the innermost one of the topmost of them there.
    View *viewAt(Point position) {
        return hitTest(position);
    }

    // Blocking modals (Modal/Dialog) are shown only through the manager: stack + ownership.
    ModalManager &modals() {
        return *m_modals;
    }

    // Runs a task at the safe point at the start of the next update tick (outside event dispatch).
    // For work that destroys widgets from their own callbacks (rebuilding a form on a value change, etc.).
    void postDeferred(std::function<void()> task);

    // Popup focus scope: while the focus is inside overlay or anchor — all is fine; as soon as the focus
    // moves outside them, onFocusOut is called (popups use it to close on focus loss).
    void addFocusScope(View *overlay, View *anchor, std::function<void()> onFocusOut);
    void removeFocusScope(View *overlay);

    void setRootView(std::shared_ptr<View> view);

    // What a view draws with, inside its draw. Asked for at each draw and not kept: it is the
    // renderer of the window, and the list a view on its way out is drawn into while that is taken.
    UIRenderer &getRenderer();
    const DrawList &getDrawList() const;
    // Single point for working with fonts: family × weight. Sans Regular is the base and the last
    // fallback. A missing pair falls back: the requested one → the same family Regular → Sans of the
    // weight → Sans Regular. Headings — Bold, small text — Medium, body — Regular; numbers/paths/IDs —
    // Mono. A family is a role or a name (fontFamily("Cinzel")); the host decides which face plays it.
    void setFontAtlas(std::shared_ptr<FontAtlas> atlas, FontWeight weight = FontWeight::Regular, FontFamily family = FontFamily::Sans);
    std::shared_ptr<FontAtlas> getFontAtlas(FontWeight weight = FontWeight::Regular, FontFamily family = FontFamily::Sans);
    // A weight of a family that is asked for and is not there yet: the host may bring it then — a
    // game rasterizes the weights of its font as its texts first use them, and pays for none it
    // does not use (a tool registers all of its faces at the start and needs no loader). Asked once
    // per family and weight; nullptr — there is none, and the pair falls back as above.
    using FontLoader = std::function<std::shared_ptr<FontAtlas>(FontWeight weight, FontFamily family)>;
    void setFontLoader(FontLoader loader);
    // The scale of every text size: the UI font size setting over the 16 the UI is designed at.
    // Geometry is not scaled; controls with a minimum height grow with their text.
    void setTextScale(float scale);
    float textScale() const {
        return m_textScale;
    }
    // The atlases or the scale were replaced: every text measures and draws itself anew — the whole
    // tree of every context, like a theme change.
    void fontsChanged();

    static Context &current();
    static bool hasCurrent() {
        return s_current != nullptr;
    }
    // Whether a context is at the address: what holds one it does not own — a window may be
    // closed under it — asks before it calls (the bindings of other languages do).
    static bool isAlive(const Context *context);
    static void forgetViewInAllContexts(View *view);

private:
    // A finger on the window.
    struct PointerState {
        View *target = nullptr; // gets the moves and the release: what took the press, or a view that took the finger
        Point position;
        // What it came down on and where, and whether the scroll views have had their offer
        // (View::takesTouch) — once it moved past the slop, or at the down when one took it.
        View *hit = nullptr;
        Point downPosition;
        double downTime = 0.0; // PointerEvent::timestamp of the down
        bool pressed = false;  // the context saw it come down
        bool offered = false;
        bool taken = false;    // a view took the finger (a scroll, a long press, a menu): no press of what is under it
        bool consumed = false; // it asked for a menu: its moves and its release go nowhere
        bool held = false;     // the long press has been decided
        double heldFor = 0.0;  // seconds since the down, while it stands still
        int clickCount = 1;    // of this press (PointerEvent::clickCount)
    };

    // Registered popup focus scope (see addFocusScope).
    struct FocusScope {
        View *overlay = nullptr;
        View *anchor = nullptr;
        std::function<void()> onFocusOut;
    };

    // An overlay to be removed at the next update, with the animate() the removal was asked in:
    // it leaves as a part of it.
    struct OverlayRemoval {
        View *overlay = nullptr;
        std::shared_ptr<TransactionState> transaction;
    };

    // Focus at the moment the overlay is shown: restored when the overlay is removed, unless the popup
    // has handed the focus outside by itself (previousFocus is nulled in forgetView when the view dies).
    struct OverlayFocusRestore {
        View *overlay = nullptr;
        View *previousFocus = nullptr;
    };

    void forgetView(View *view);
    void notifyFocusScopes(View *focus); // close the popups whose focus scopes the focus has left
    void flushOverlayRemovals();
    void removeAllOverlays();
    // Hover tooltips: show timer, hiding, lookup of the nearest ancestor with a tooltip.
    void updateTooltip(double deltaTime);
    void hideTooltip();
    View *resolveTooltipTarget(View *view) const;
    // A passive overlay: a view of the size of the window drawn above the overlays, which takes no
    // pointer — the tooltip, the caption of a drag. The latest lies on top.
    void addPassiveOverlay(std::shared_ptr<View> overlay);
    void removePassiveOverlay(View *overlay);
    View *hitTest(Point position);
    View *focusTargetFor(View *target) const;
    // The caret of the focused text is not cut by a view above it that clips.
    bool caretInSight() const;
    bool scrollCaretIntoSight();
    void collectFocusableViews(View *view, std::vector<View *> &views) const;
    void cancelInteractionInSubtree(View *view);
    // Offers a finger to the views from what it came down on up to the root (View::takesTouch,
    // View::keepsTouch); the one that takes it becomes its target. Returns it, or null.
    View *offerTouch(int pointerId, const PointerEvent &event, Point moved);
    // The fingers that stand still: one that did for LONG_PRESS is offered as a long press
    // (View::longPress), and asks for a menu when no view takes it (View::contextMenu).
    void updateHeldTouches(double deltaTime);
    void holdTouch(int pointerId);
    // The moment of an event whose host does not know it: the clock of the context.
    void stamp(double &timestamp) const {
        if (timestamp <= 0.0) { timestamp = m_clock; }
    }
    // Which press of a chain this one is: counts it and returns the count.
    int countClick(const PointerEvent &event);
    bool dispatchContextMenu(View *target, PointerEvent &event); // true — a view answered
    void updateHoveredView(Point position);
    void dispatchPointerDown(View *target, PointerEvent &event);
    void dispatchPointerUp(View *target, PointerEvent &event);
    void dispatchPointerMove(View *target, PointerEvent &event);
    View *dispatchScroll(View *target, ScrollEvent &event); // → the view that took the event, nullptr — none
    void dispatchKeyDown(View *target, KeyEvent &event);
    void dispatchKeyUp(View *target, KeyEvent &event);

    static Context *s_current;
    static std::vector<Context *> s_contexts;
    static void forgetFocusInAllContexts(View *view);
    std::shared_ptr<View> m_rootView;
    std::unique_ptr<UIRenderer> m_renderer;
    std::unique_ptr<ModalManager> m_modals;
    std::unique_ptr<DragSession> m_drag; // drag and drop (Runtime/DragSession.hpp)
    std::unique_ptr<Animator> m_animator;  // everything that moves (Runtime/Animator.hpp)
    UIRenderer *m_pictureTarget = nullptr; // while a view that leaves is drawn into a list of its own
    UICamera m_camera;
    // Fonts by family id, each with its three weights (the FontWeight values index the array).
    static constexpr int kFontWeightCount = 3; // Regular, Medium, Bold
    std::unordered_map<uint32_t, std::array<std::shared_ptr<FontAtlas>, kFontWeightCount>> m_fonts;
    FontLoader m_fontLoader;
    std::unordered_map<uint32_t, std::array<bool, kFontWeightCount>> m_fontsAsked; // of the loader
    float m_textScale = 1.f;
    Size m_viewportSize;
    Size m_dpiScale;
    EdgeInsets m_safeAreaInsets;
    View *m_hoveredView;
    View *m_mouseCaptureView;
    View *m_focusedView;
    std::vector<std::weak_ptr<View>> m_focusHistory; // the views that had the focus, the latest last
    std::optional<Point> m_mousePosition;            // empty until the mouse is seen
    std::unordered_map<int, PointerState> m_touchPointers;
    bool m_needsRedraw = true;
    bool m_revealsCaret = false;
    // The passes of one layout, while views ask for another: ones that never agree go on in the
    // next update.
    static constexpr int LAYOUT_PASSES = 16;
    bool m_isLayingOut = false;
    uint32_t m_layoutNumber = 0; // of the layout being made: a view knows the one it came in (View::enteredNow)
    bool m_isRendering = false;
    bool m_hoverIsStale = false; // a layout was made since the hover was last looked for
    uint64_t m_layoutPassCount = 0;
    std::vector<std::shared_ptr<View>> m_overlays;
    std::vector<OverlayRemoval> m_overlaysToRemove;
    std::vector<OverlayFocusRestore> m_overlayFocusRestore; // focus before each overlay was shown
    std::vector<std::function<void()>> m_deferredTasks; // one-shot tick-start tasks (postDeferred)
    std::vector<FocusScope> m_focusScopes;                          // focus scopes of the open popups
    std::function<bool(const KeyEvent &)> m_unhandledKeyDownHandler; // accelerators / hotkeys
    std::vector<std::shared_ptr<View>> m_passiveOverlays;            // addPassiveOverlay
    // Tooltip: the hover target (with a non-empty tooltip), the accumulated hover time and
    // the shown bubble (a passive overlay).
    View *m_tooltipTargetView = nullptr;
    double m_tooltipElapsed = 0.0;
    std::shared_ptr<View> m_tooltipView;
    // A trackpad swipe belongs to the view that took its first event: what moves under the
    // pointer while it lasts (a form that scrolls a preview under the fingers) does not take
    // the rest of it. The swipe is over when no event came for a moment.
    View *m_scrollGestureView = nullptr;
    double m_scrollGestureTime = -100.0;
    bool m_scrollGestureCoasting = false; // the fingers are off: what arrives is the momentum of the swipe
    double m_clock = 0.0;                 // monotonic time (accumulated in update)
    // The chain of clicks: when and where the last press came down, what it was, and which press
    // of the chain it was (1, 2, …).
    double m_lastClickTime = -100.0;
    Point m_lastClickPosition;
    PointerType m_lastClickType = PointerType::Mouse;
    PointerButton m_lastClickButton = PointerButton::None;
    int m_clickCount = 0;

    friend class View;
    friend struct ViewInternal;
    friend class DragSession;
    friend class Animator;
};

} // namespace PandaUI
