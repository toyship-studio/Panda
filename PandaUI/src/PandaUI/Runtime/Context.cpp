#include "PandaUI/Runtime/Context.hpp"

#include "PandaUI/Core/Profile.hpp"
#include "PandaUI/Core/Theme.hpp"
#include "PandaUI/Core/Utf8.hpp"
#include "PandaUI/Elements/ScrollView.hpp"
#include "PandaUI/Elements/Tooltip.hpp"
#include "PandaUI/Rendering/UIRenderer.hpp"
#include "PandaUI/Runtime/Animator.hpp"
#include "PandaUI/Runtime/DragSession.hpp"
#include "PandaUI/Runtime/ModalManager.hpp"

#include <algorithm>
#include <cassert>
#include <string>
#include <utility>

namespace PandaUI {

namespace {

    constexpr double TOOLTIP_DELAY = 0.5; // seconds of hovering before the tooltip is shown
    constexpr float CARET_MARGIN = 8.f;   // the room a caret scrolled into sight is given around it
    // A press in the place of the one before and soon after it is the next click of a chain — a
    // double click, a triple one (PointerEvent::clickCount).
    constexpr double CLICK_CHAIN_INTERVAL = 0.35;                   // seconds from one press to the next
    constexpr float CLICK_CHAIN_DISTANCE = 5.f;                     // how far apart the two may be, for a mouse
    constexpr float TAP_CHAIN_DISTANCE = 2.f * Context::TOUCH_SLOP; // and for a finger, which lands less exactly

    bool isViewOrDescendantOf(const View *target, const View *root) {
        if (!target || !root) { return false; }
        for (const View *view = target; view; view = view->getSuperview()) {
            if (view == root) { return true; }
        }
        return false;
    }

    Cursor resolveCursor(View *target) {
        for (View *view = target; view; view = view->getSuperview()) {
            // A disabled view offers nothing to do: it does not give the pointer its cursor.
            if (view->isEnabled() && view->getCursor() != Cursor::Inherit) { return view->getCursor(); }
        }
        return Cursor::Arrow;
    }

    // The responder chain from the target to the root, taken before the first handler runs and
    // held alive for the whole dispatch: a handler may remove its own view (a button whose click
    // rebuilds the list it sits in) without the chain being pulled from under us — as UIKit keeps
    // the sender alive during an action.
    struct ResponderChain {
        std::vector<std::shared_ptr<View>> owners;
        std::vector<View *> views;
        // From the window to the coordinates each view works in (View::convertFromWindow); none
        // while no view of the chain is scaled or turned — the two are the same then.
        std::vector<AffineTransform> fromWindow;

        explicit ResponderChain(View *target) {
            bool transformed = false;
            for (View *view = target; view; view = view->getSuperview()) {
                views.push_back(view);
                transformed = transformed || !view->getTransform().isIdentity();
                if (std::shared_ptr<View> owner = view->weak_from_this().lock()) { owners.push_back(std::move(owner)); }
            }
            if (!transformed) { return; }
            // From the root down: a view is in the window through its own transform, then
            // through those of the views above it.
            fromWindow.resize(views.size());
            AffineTransform toWindow;
            for (size_t index = views.size(); index-- > 0;) {
                toWindow = toWindow * views[index]->getTransform();
                fromWindow[index] = toWindow.inverted();
            }
        }

        // A position and a distance of the window as the view at `index` has them.
        Point positionFor(size_t index, Point position) const {
            return fromWindow.empty() ? position : fromWindow[index].apply(position);
        }
        Point distanceFor(size_t index, Point distance) const {
            return fromWindow.empty() ? distance : fromWindow[index].applyToVector(distance);
        }

        // The first view that handles the event ends the dispatch. A disabled view takes no input:
        // it is passed over, and the event goes on to the views above it. An event that has a
        // place is handed to each view in the coordinates of that view.
        template<typename Event, typename Handler>
        void dispatch(Event &event, Handler handler) const {
            if constexpr (requires { event.position; }) {
                if (!fromWindow.empty()) {
                    const Point position = event.position;
                    const Point delta = event.delta;
                    for (size_t index = 0; index < views.size() && !event.isHandled; ++index) {
                        View *view = views[index];
                        if (!view->isEnabled()) { continue; }
                        event.position = fromWindow[index].apply(position);
                        event.delta = fromWindow[index].applyToVector(delta);
                        if (handler(view, event)) { event.isHandled = true; }
                    }
                    event.position = position;
                    event.delta = delta;
                    return;
                }
            }
            for (View *view : views) {
                if (event.isHandled) { break; }
                if (!view->isEnabled()) { continue; }
                if (handler(view, event)) { event.isHandled = true; }
            }
        }
    };

} // namespace

Context *Context::s_current = nullptr;
std::vector<Context *> Context::s_contexts;

Context &Context::current() {
    assert(s_current != nullptr && "UICONTEXT IS NOT CURRENTLY RENDERING");
    return *s_current;
}

Context::Context()
    : m_rootView(nullptr)
    , m_renderer(std::make_unique<UIRenderer>())
    , m_modals(std::make_unique<ModalManager>(*this))
    , m_drag(std::make_unique<DragSession>(*this))
    , m_animator(std::make_unique<Animator>(*this))
    , m_viewportSize()
    , m_dpiScale(1.f, 1.f)
    , m_safeAreaInsets()
    , m_hoveredView(nullptr)
    , m_mouseCaptureView(nullptr)
    , m_focusedView(nullptr)
    , m_mousePosition() {
    // The theme change is hooked up to refreshing all contexts once. It is installed lazily (at runtime,
    // not in static-init) so as not to depend on the static initialization order across TUs.
    static const bool themeHandlerInstalled = [] {
        setThemeChangedHandler([] {
            for (Context *context : s_contexts) {
                if (context->m_rootView) { context->m_rootView->propagateThemeChanged(); }
                context->setNeedsRedraw();
            }
        });
        return true;
    }();
    (void)themeHandlerInstalled;

    m_camera.setViewportSize(m_viewportSize);
    m_renderer->setViewportSize(m_viewportSize, m_dpiScale);
    m_renderer->setViewProj(m_camera.getProjection());
    s_contexts.push_back(this);
    if (m_rootView) { m_rootView->setBackgroundColor(Color(0x00000000)); }
}

Context::~Context() {
    // What waited only for this window is not called anymore: everything of the window that may
    // hold a transaction lets go of it here (the animator does the same for its runs).
    const Animator::Teardown teardown;
    if (m_rootView) { m_rootView->setContext(nullptr); }
    for (const auto &overlay : m_overlays) { overlay->setContext(nullptr); }
    for (const auto &layer : m_passiveLayers) { layer->setContext(nullptr); }
    m_overlays.clear();
    m_overlaysToRemove.clear();
    m_deferredTasks.clear();
    s_contexts.erase(std::remove(s_contexts.begin(), s_contexts.end(), this), s_contexts.end());
    if (s_current == this) { s_current = nullptr; }
}

void Context::setFontAtlas(std::shared_ptr<FontAtlas> atlas, FontWeight weight, FontFamily family) {
    m_fonts[static_cast<uint32_t>(family)][static_cast<int>(weight)] = std::move(atlas);
}

void Context::setFontLoader(FontLoader loader) {
    m_fontLoader = std::move(loader);
    m_fontsAsked.clear();
}

std::shared_ptr<FontAtlas> Context::getFontAtlas(FontWeight weight, FontFamily family) {
    const int w = static_cast<int>(weight);
    const int regular = static_cast<int>(FontWeight::Regular);
    const uint32_t familyId = static_cast<uint32_t>(family);
    if (const auto it = m_fonts.find(familyId); it != m_fonts.end() && it->second[w]) { return it->second[w]; }
    // The pair is not there: the host is asked for it, once.
    if (m_fontLoader) {
        bool &asked = m_fontsAsked[familyId][static_cast<size_t>(w)];
        if (!asked) {
            asked = true;
            if (std::shared_ptr<FontAtlas> atlas = m_fontLoader(weight, family)) {
                m_fonts[familyId][static_cast<size_t>(w)] = atlas;
                return atlas;
            }
        }
    }
    if (const auto it = m_fonts.find(familyId); it != m_fonts.end()) {
        if (it->second[regular]) { return it->second[regular]; } // the family without this weight
    }
    // The base family: the weight, then Regular.
    if (const auto sans = m_fonts.find(static_cast<uint32_t>(FontFamily::Sans)); sans != m_fonts.end()) {
        if (sans->second[w]) { return sans->second[w]; }
        return sans->second[regular];
    }
    return nullptr;
}

void Context::setTextScale(float scale) {
    m_textScale = scale > 0.f ? scale : 1.f;
}

void Context::fontsChanged() {
    notifyAppearanceChanged(); // every context restyles: the texts re-measure with the new atlases
}

bool Context::update(double deltaTime) {
    PANDA_UI_PROFILE_SCOPE_N("PandaUI::Context::update");
    if (!m_rootView) { return false; }

    Context *previous = s_current;
    s_current = this;
    m_clock += deltaTime; // monotonic clock (for double-click detection)

    // Overlays (popup/menu) with a deferred removal are removed at a safe point — before update/render.
    flushOverlayRemovals();

    // Deferred tasks (postDeferred): swap before the call — a task may post new ones.
    if (!m_deferredTasks.empty()) {
        std::vector<std::function<void()>> tasks;
        tasks.swap(m_deferredTasks);
        for (auto &task : tasks) { task(); }
    }

    // The animate() calls that had nothing to wait for hear that they are over.
    Animator::callCompletions();

    // A finger that has stood still long enough is a long press (View::longPress).
    updateHeldTouches(deltaTime);

    // Animations, caret blinking and scroll physics step every tick and mark the
    // context dirty only when they actually change something.
    m_rootView->updateHierarchy(deltaTime);
    for (const auto &overlay : m_overlays) { overlay->updateHierarchy(deltaTime); }

    // Hover tooltip: accumulates time and shows/hides the bubble (marks redraw by itself).
    updateTooltip(deltaTime);

    // A layout change also arms redraw (setNeedsLayout calls setNeedsDisplay),
    // but the needsLayout check is duplicated so that a missed display flag never
    // cancels a required relayout.
    bool needsLayout = m_rootView->needsLayout();
    for (const auto &overlay : m_overlays) { needsLayout = needsLayout || overlay->needsLayout(); }
    for (const auto &layer : m_passiveLayers) { needsLayout = needsLayout || layer->needsLayout(); }
    bool shouldRedraw = m_needsRedraw || needsLayout;
    // Reset before layout/render: if they dirty something again (for example,
    // ScrollView finishes computing the content size in viewDidCalculateLayout), it survives until
    // the next frame instead of being lost.
    m_needsRedraw = false;
    layoutIfNeeded();

    // The caret of the focused text comes into sight now that the frames are the ones to be drawn.
    bool caretRevealed = false;
    if (m_revealsCaret) {
        m_revealsCaret = false;
        const bool dirtied = m_needsRedraw;
        caretRevealed = scrollCaretIntoSight();
        m_needsRedraw = dirtied; // the scroll is drawn in this frame: it asks for no frame of its own
        shouldRedraw = shouldRedraw || caretRevealed;
    }

    // The content may have moved under a still cursor (scroll/virtualization/list expansion) —
    // recompute the hover from the last mouse position after the layout, otherwise the hover "sticks"
    // to the row that has left, and the one that has arrived is not highlighted. Only when a layout
    // was made — in this update or since the last one (an animate() lays out where it is called).
    if ((m_hoverIsStale || caretRevealed) && !m_mouseCaptureView && !m_drag->isActive()) {
        updateHoveredView(m_mousePosition);
    }
    m_hoverIsStale = false;

    // What is on its way moves on to this frame: the views are where they go, what is drawn of
    // them follows (Animator).
    if (m_animator->step(m_clock)) { shouldRedraw = true; }

    if (shouldRedraw) {
        m_isRendering = true;
        m_renderer->begin();
        {
            PANDA_UI_PROFILE_SCOPE_N("PandaUI::View::render root");
            m_rootView->render(Point());
            for (const auto &overlay : m_overlays) { overlay->render(Point()); }
            m_animator->drawLayerPictures(*m_renderer, Animator::Change::Overlay);
            for (const auto &layer : m_passiveLayers) { layer->render(Point()); }
            m_animator->drawLayerPictures(*m_renderer, Animator::Change::Passive);
        }
        m_renderer->end();
        m_isRendering = false;
    }

    // What came to rest in the frame just made: the animate() calls it was of hear that they
    // are over.
    Animator::callCompletions();

    s_current = previous;
    return shouldRedraw;
}

void Context::layoutIfNeeded() {
    const auto needs = [](const std::shared_ptr<View> &view) { return view->needsLayout(); };
    const bool rootNeeds = m_rootView && m_rootView->needsLayout();
    if (!rootNeeds && std::none_of(m_overlays.begin(), m_overlays.end(), needs) &&
        std::none_of(m_passiveLayers.begin(), m_passiveLayers.end(), needs)) {
        return;
    }
    // A layout does not take the caret of the text being typed out of sight (Context::revealCaret).
    const bool caretWasInSight = !m_revealsCaret && caretInSight();
    ++m_layoutPassCount;
    PANDA_UI_PROFILE_SCOPE_N("PandaUI::Context::layoutIfNeeded");
    Context *previous = s_current;
    s_current = this;
    // Inside an animate() the views that were shown go to their new frames by its animation.
    const TransactionRef transaction = Animator::currentAnimated();
    const bool wasLayingOut = m_isLayingOut;
    m_isLayingOut = true;
    if (rootNeeds) { m_rootView->calculateLayout(transaction); }
    for (const auto &overlay : m_overlays) {
        if (overlay->needsLayout()) { overlay->calculateLayout(transaction); }
    }
    for (const auto &layer : m_passiveLayers) {
        if (layer->needsLayout()) { layer->calculateLayout(transaction); }
    }
    m_isLayingOut = wasLayingOut;
    m_hoverIsStale = true;
    s_current = previous;
    if (caretWasInSight && m_focusedView && !caretInSight()) { revealCaret(); }
}

bool Context::isAnimating() const {
    return m_animator->isAnimating() || Animator::hasCompletions();
}

bool Context::caretInSight() const {
    const TextInput *input = focusedTextInput();
    if (!input) { return false; }
    const Rect caret = input->caretRect();
    const float slack = 0.5f; // frames are whole points, a caret is not
    for (const View *above = m_focusedView->getSuperview(); above != nullptr; above = above->getSuperview()) {
        if (!above->clipsToBounds()) { continue; }
        const Rect bounds = above->getWorldFrame();
        if (caret.origin.x < bounds.origin.x - slack || caret.origin.y < bounds.origin.y - slack ||
            caret.origin.x + caret.size.width > bounds.origin.x + bounds.size.width + slack ||
            caret.origin.y + caret.size.height > bounds.origin.y + bounds.size.height + slack) {
            return false;
        }
    }
    return true;
}

bool Context::scrollCaretIntoSight() {
    const TextInput *input = focusedTextInput();
    if (!input) { return false; }
    bool scrolled = false;
    // Nearest first: what a scroll view moved is where the next one above finds the caret.
    for (View *above = m_focusedView->getSuperview(); above != nullptr; above = above->getSuperview()) {
        // With some room around it, as far as the view goes: the caret does not sit on the very
        // edge, and on the first or the last line the inset of the field comes into sight with it.
        const Rect caret = input->caretRect();
        const Rect frame = m_focusedView->getWorldFrame();
        const float left = std::max(frame.origin.x, caret.origin.x - CARET_MARGIN);
        const float top = std::max(frame.origin.y, caret.origin.y - CARET_MARGIN);
        const float right =
            std::min(frame.origin.x + frame.size.width, caret.origin.x + caret.size.width + CARET_MARGIN);
        const float bottom =
            std::min(frame.origin.y + frame.size.height, caret.origin.y + caret.size.height + CARET_MARGIN);
        auto *scrollView = dynamic_cast<ScrollView *>(above);
        if (scrollView == nullptr) { continue; }
        if (scrollView->scrollToVisible(Rect(left, top, std::max(0.f, right - left), std::max(0.f, bottom - top)))) {
            scrolled = true;
        }
    }
    return scrolled;
}

void Context::updateViewportSize(Size size, Size dpiScale) {
    // What it has already is no change: nothing is laid out and nothing is redrawn for it. Every
    // view that takes the size of the viewport got it when it joined (the root, an overlay, a
    // passive layer).
    if (size.width == m_viewportSize.width && size.height == m_viewportSize.height &&
        dpiScale.width == m_dpiScale.width && dpiScale.height == m_dpiScale.height) {
        return;
    }
    m_viewportSize = size;
    m_dpiScale = dpiScale;
    m_camera.setViewportSize(size);
    m_renderer->setViewportSize(size, dpiScale);
    m_renderer->setViewProj(m_camera.getProjection());

    if (m_rootView) { m_rootView->layoutSetSize(size); }
    for (const auto &overlay : m_overlays) { overlay->layoutSetSize(size); }
    for (const auto &layer : m_passiveLayers) { layer->layoutSetSize(size); }
    layoutIfNeeded();
}

void Context::setSafeAreaInsets(EdgeInsets insets) {
    if (m_safeAreaInsets == insets) { return; }
    m_safeAreaInsets = insets;
    // Every view of the window hears of it (View::safeAreaInsetsChanged), a modal over the root
    // as well; what follows the insets lays itself out anew.
    if (m_rootView) { m_rootView->propagateSafeAreaInsetsChanged(); }
    for (size_t i = 0; i < m_overlays.size(); ++i) {
        const std::shared_ptr<View> overlay = m_overlays[i];
        overlay->propagateSafeAreaInsetsChanged();
    }
    setNeedsRedraw();
}

void Context::setRootView(std::shared_ptr<View> view) {
    setFocusedView(nullptr);
    removeAllOverlays();
    hideTooltip();
    m_tooltipTargetView = nullptr;
    m_drag->cancel();
    if (m_rootView) {
        forgetView(m_rootView.get());
        m_rootView->m_superview = nullptr;
        m_rootView->setContext(nullptr);
    }
    m_rootView = std::move(view);
    if (m_rootView) {
        m_rootView->m_superview = nullptr;
        m_rootView->setContext(this);
        m_rootView->layoutSetSize(m_viewportSize);
        m_rootView->setNeedsLayout();
    }
}

UIRenderer &Context::getRenderer() {
    return m_pictureTarget != nullptr ? *m_pictureTarget : *m_renderer;
}

const DrawList &Context::getDrawList() const {
    return m_renderer->getDrawList();
}

Cursor Context::getCurrentCursor() const {
    return resolveCursor(m_mouseCaptureView ? m_mouseCaptureView : m_hoveredView);
}

bool Context::handlePointerDown(PointerEvent event) {
    if (!m_rootView) { return false; }
    hideTooltip(); // a click hides the tooltip
    layoutIfNeeded();

    event.clickCount = countClick(event);

    if (event.type == PointerType::Mouse) {
        m_mousePosition = event.position;
        m_drag->pressed(event.position);
        View *target = hitTest(m_mousePosition);
        setFocusedView(focusTargetFor(target));
        // The secondary button asks for the menu of what is under it (View::contextMenu). Only
        // when no view answers is it a press like any other: a viewport turns its camera with it.
        if (event.button == PointerButton::Right && dispatchContextMenu(target, event)) { return true; }
        // The capture is taken BEFORE the dispatch: a handler may destroy the view it sits in (a
        // press that rebuilds the form), and forgetView then clears the capture. Set after the
        // dispatch, it would point at a dead view and the release would be sent into it.
        m_mouseCaptureView = target;
        dispatchPointerDown(target, event);
        if (!event.isHandled) { m_mouseCaptureView = nullptr; }
        return event.isHandled;
    }

    event.isPrimary = m_touchPointers.empty();
    View *target = hitTest(event.position);
    // Before the dispatch, as the mouse capture: a handler may destroy the view (forgetView clears it).
    PointerState &state = m_touchPointers[event.pointerId];
    state = PointerState();
    state.target = target;
    state.hit = target;
    state.position = event.position;
    state.downPosition = event.position;
    state.clickCount = event.clickCount;
    state.pressed = true;
    // A scroll view still moving under the finger takes it at once: the touch stops it and presses
    // nothing (UIKit). Otherwise the press goes to what is under the finger, as a click does — but
    // the focus waits for the release: a finger that turns out to scroll a list focuses nothing.
    if (offerTouch(event.pointerId, event, Point()) != nullptr) { return true; }
    dispatchPointerDown(target, event);
    if (!event.isHandled) {
        const auto it = m_touchPointers.find(event.pointerId);
        if (it != m_touchPointers.end()) { it->second.target = nullptr; }
    }
    return event.isHandled;
}

int Context::countClick(const PointerEvent &event) {
    const float reach = event.type == PointerType::Touch ? TAP_CHAIN_DISTANCE : CLICK_CHAIN_DISTANCE;
    const float dx = event.position.x - m_lastClickPosition.x;
    const float dy = event.position.y - m_lastClickPosition.y;
    const bool nearLast = dx >= -reach && dx <= reach && dy >= -reach && dy <= reach;
    // The same kind of press as the one before: a left click after a right one starts anew.
    const bool sameKind = event.type == m_lastClickType && event.button == m_lastClickButton;
    m_clickCount = (m_clock - m_lastClickTime <= CLICK_CHAIN_INTERVAL && nearLast && sameKind) ? m_clickCount + 1 : 1;
    m_lastClickTime = m_clock;
    m_lastClickPosition = event.position;
    m_lastClickType = event.type;
    m_lastClickButton = event.button;
    return m_clickCount;
}

bool Context::handlePointerUp(PointerEvent event) {
    if (!m_rootView) { return false; }
    layoutIfNeeded();

    if (event.type == PointerType::Mouse) {
        m_mousePosition = event.position;
        event.clickCount = std::max(1, m_clickCount); // of the press this release ends
        // A release that ends a drag is its drop, and nobody's click.
        if (m_drag->released(event.position)) {
            m_mouseCaptureView = nullptr;
            updateHoveredView(m_mousePosition);
            return true;
        }
        View *target = m_mouseCaptureView ? m_mouseCaptureView : hitTest(m_mousePosition);
        dispatchPointerUp(target, event);
        m_mouseCaptureView = nullptr;
        updateHoveredView(m_mousePosition);
        return event.isHandled;
    }

    auto it = m_touchPointers.find(event.pointerId);
    if (it == m_touchPointers.end()) { return false; }
    event.position = it->second.position;
    event.isPrimary = m_touchPointers.begin()->first == event.pointerId;
    event.clickCount = it->second.clickCount;
    if (it->second.consumed) { // it asked for a menu: the release is nobody's
        m_touchPointers.erase(it);
        return true;
    }
    // The finger was a press, of a view or of nothing: the focus goes where a click would take it.
    if (!it->second.taken) {
        setFocusedView(focusTargetFor(it->second.hit));
        it = m_touchPointers.find(event.pointerId); // what lost the focus may have changed the views
        if (it == m_touchPointers.end()) { return false; }
    }
    dispatchPointerUp(it->second.target, event);
    m_touchPointers.erase(event.pointerId);
    return event.isHandled;
}

bool Context::handlePointerMove(PointerEvent event) {
    if (!m_rootView) { return false; }
    layoutIfNeeded();

    if (event.type == PointerType::Mouse) {
        m_mousePosition = event.position;

        // A press that moves far enough may become a drag, and a drag takes the moves.
        if (m_drag->moved(event.position, m_mouseCaptureView)) { return true; }

        if (!m_mouseCaptureView) { updateHoveredView(m_mousePosition); }
        View *target = m_mouseCaptureView ? m_mouseCaptureView : hitTest(m_mousePosition);
        dispatchPointerMove(target, event);
        return event.isHandled;
    }

    auto it = m_touchPointers.find(event.pointerId);
    View *target = nullptr;
    if (it != m_touchPointers.end()) {
        event.delta = Point(event.position.x - it->second.position.x, event.position.y - it->second.position.y);
        event.clickCount = it->second.clickCount;
        it->second.position = event.position;
        if (it->second.consumed) { return true; } // it asked for a menu: its moves are nobody's
        // Past the slop the finger is a drag: a scroll view it came down in may take it now, from
        // a button as well as from its background — what had the press lets go. It is no tap and
        // no long press any more, and the press after it starts a chain of its own.
        const Point moved(event.position.x - it->second.downPosition.x, event.position.y - it->second.downPosition.y);
        if (!it->second.offered && moved.x * moved.x + moved.y * moved.y >= TOUCH_SLOP * TOUCH_SLOP) {
            forgetLastClick();
            offerTouch(event.pointerId, event, moved);
            it = m_touchPointers.find(event.pointerId); // what was cancelled may have changed the views
        }
        target = it != m_touchPointers.end() && it->second.target ? it->second.target : hitTest(event.position);
    } else {
        // A finger the context saw no press of: its moves go to what is under it.
        target = hitTest(event.position);
        PointerState &state = m_touchPointers[event.pointerId];
        state.target = target;
        state.hit = target;
        state.position = event.position;
        state.downPosition = event.position;
        state.offered = true;
    }

    event.isPrimary = m_touchPointers.begin()->first == event.pointerId;
    dispatchPointerMove(target, event);
    return event.isHandled;
}

bool Context::handleScroll(ScrollEvent event) {
    if (!m_rootView) { return false; }
    hideTooltip(); // scrolling hides the tooltip
    layoutIfNeeded();
    if (!event.isTrackpad) {
        m_scrollGestureView = nullptr;
        dispatchScroll(hitTest(event.position), event);
        return event.isHandled;
    }
    // The swipe in progress goes on to the view that took it (see m_scrollGestureView); a new
    // one starts where the pointer is.
    constexpr double GESTURE_GAP = 0.2; // seconds without an event: the fingers were lifted and the momentum ended
    // The fingers went down again while the last swipe still coasted: that is another swipe.
    const bool startsAnother = m_scrollGestureCoasting && !event.isMomentum;
    const bool continues =
        m_scrollGestureView != nullptr && !startsAnother && m_clock - m_scrollGestureTime < GESTURE_GAP;
    m_scrollGestureView = dispatchScroll(continues ? m_scrollGestureView : hitTest(event.position), event);
    m_scrollGestureTime = m_clock;
    m_scrollGestureCoasting = event.isMomentum || event.isGestureEnded;
    return event.isHandled;
}

bool Context::handleKeyDown(KeyEvent event) {
    if (!m_rootView) { return false; }

    if (m_drag->isActive() && event.key == Key::Escape) {
        m_drag->cancel();
        m_mouseCaptureView = nullptr;
        return true;
    }

    if (event.key == Key::Tab) {
        event.isHandled = event.isShiftDown ? focusPreviousView() : focusNextView();
        return event.isHandled;
    }

    if (m_focusedView && !m_focusedView->canBecomeFocused()) { setFocusedView(nullptr); }
    dispatchKeyDown(m_focusedView, event);
    // Not consumed by the focus chain (or there is no focus) → hand over to the accelerators / hotkey manager.
    // BUT not while a text input has the focus: it takes characters as typed text (TextInput::insertText) and
    // does NOT mark KeyDown as handled, so single-key hotkeys (e.g. Z) would otherwise fire right while typing.
    // And not while a popup is open: a menu/popover is modal for the keyboard — hotkeys
    // must not fire "through" an open menu.
    if (!event.isHandled && m_unhandledKeyDownHandler && !focusedTextInput() && m_overlays.empty()) {
        event.isHandled = m_unhandledKeyDownHandler(event);
    }
    return event.isHandled;
}

void Context::setUnhandledKeyDownHandler(std::function<bool(const KeyEvent &)> handler) {
    m_unhandledKeyDownHandler = std::move(handler);
}

bool Context::handleKeyUp(KeyEvent event) {
    if (!m_rootView) { return false; }
    if (m_focusedView && !m_focusedView->canBecomeFocused()) { setFocusedView(nullptr); }
    dispatchKeyUp(m_focusedView, event);
    return event.isHandled;
}

bool Context::handleTextInput(TextInputEvent event) {
    if (!m_rootView) { return false; }
    if (m_focusedView && !m_focusedView->canBecomeFocused()) { setFocusedView(nullptr); }
    // What is typed goes to the text input that has the focus, and to no other view.
    TextInput *input = focusedTextInput();
    if (!input || event.codepoint == 0) { return false; }
    // A handler of the change may take the field out of the tree: it lives until the call is over.
    const std::shared_ptr<View> owner = m_focusedView->weak_from_this().lock();
    std::string text;
    Utf8::append(text, event.codepoint);
    return input->insertText(text);
}

TextInput *Context::focusedTextInput() const {
    // A view is a text input by deriving from TextInput: the cast is the question.
    return dynamic_cast<TextInput *>(m_focusedView);
}

bool Context::handleEvent(const Event &event) {
    switch (event.type) {
        case EventType::WindowResize:
            setSafeAreaInsets(event.safeAreaInsets);
            updateViewportSize(event.windowSize, event.dpiScale);
            return false;
        case EventType::PointerDown:
            return handlePointerDown(event.pointer);
        case EventType::PointerUp:
            return handlePointerUp(event.pointer);
        case EventType::PointerMove:
            return handlePointerMove(event.pointer);
        case EventType::Scroll:
            return handleScroll(event.scroll);
        case EventType::KeyDown:
            return handleKeyDown(event.key);
        case EventType::KeyUp:
            return handleKeyUp(event.key);
        case EventType::TextInput:
            return handleTextInput(event.textInput);
        case EventType::WindowCloseRequest:
        case EventType::None:
            return false;
    }
    return false;
}

void Context::setFocusedView(View *view) {
    if (view && !view->canBecomeFocused()) { view = nullptr; }
    if (m_focusedView == view) { return; }

    if (m_focusedView) { m_focusedView->setFocused(false); }
    m_focusedView = view;
    if (m_focusedView) {
        // Where the focus has been (lastFocusedInside): each view once, the latest last; the
        // views that are gone leave the list.
        std::erase_if(m_focusHistory, [view](const std::weak_ptr<View> &entry) {
            const std::shared_ptr<View> alive = entry.lock();
            return !alive || alive.get() == view;
        });
        m_focusHistory.push_back(m_focusedView->weak_from_this());
        m_focusedView->setFocused(true);
    }
    notifyFocusScopes(view); // popups close if the focus has moved outside them
}

std::shared_ptr<View> Context::lastFocusedInside(const View *root) const {
    for (auto it = m_focusHistory.rbegin(); it != m_focusHistory.rend(); ++it) {
        std::shared_ptr<View> view = it->lock();
        if (view && isViewOrDescendantOf(view.get(), root)) { return view; }
    }
    return nullptr;
}

void Context::addFocusScope(View *overlay, View *anchor, std::function<void()> onFocusOut) {
    m_focusScopes.push_back({overlay, anchor, std::move(onFocusOut)});
}

void Context::removeFocusScope(View *overlay) {
    m_focusScopes.erase(
        std::remove_if(m_focusScopes.begin(), m_focusScopes.end(), [overlay](const FocusScope &scope) {
            return scope.overlay == overlay;
        }),
        m_focusScopes.end()
    );
}

void Context::notifyFocusScopes(View *focus) {
    if (m_focusScopes.empty()) { return; }
    // A copy: onFocusOut usually closes the popup and calls removeFocusScope (which modifies the list).
    const std::vector<FocusScope> scopes = m_focusScopes;
    for (const FocusScope &scope : scopes) {
        const bool inside = isViewOrDescendantOf(focus, scope.overlay) || isViewOrDescendantOf(focus, scope.anchor);
        if (!inside && scope.onFocusOut) { scope.onFocusOut(); }
    }
}

bool Context::focusNextView() {
    std::vector<View *> focusableViews;
    // While a popup is open — Tab is trapped in the top overlay (a menu/popover is modal for the keyboard).
    View *traversalRoot = m_overlays.empty() ? m_rootView.get() : m_overlays.back().get();
    collectFocusableViews(traversalRoot, focusableViews);
    if (!m_overlays.empty()) {
        // The Popup itself is a frame, not an interactive element: it is excluded from the Tab cycle. If there
        // is nothing to focus inside — Tab is simply swallowed (the focus does not escape under the popup).
        focusableViews.erase(
            std::remove(focusableViews.begin(), focusableViews.end(), traversalRoot), focusableViews.end()
        );
        if (focusableViews.empty()) { return true; }
    }
    if (focusableViews.empty()) {
        setFocusedView(nullptr);
        return false;
    }

    if (!m_focusedView) {
        setFocusedView(focusableViews.front());
        return true;
    }

    auto current = std::find(focusableViews.begin(), focusableViews.end(), m_focusedView);
    if (current == focusableViews.end() || ++current == focusableViews.end()) {
        setFocusedView(focusableViews.front());
    } else {
        setFocusedView(*current);
    }
    return true;
}

bool Context::focusPreviousView() {
    std::vector<View *> focusableViews;
    View *traversalRoot = m_overlays.empty() ? m_rootView.get() : m_overlays.back().get();
    collectFocusableViews(traversalRoot, focusableViews);
    if (!m_overlays.empty()) {
        focusableViews.erase(
            std::remove(focusableViews.begin(), focusableViews.end(), traversalRoot), focusableViews.end()
        );
        if (focusableViews.empty()) { return true; }
    }
    if (focusableViews.empty()) {
        setFocusedView(nullptr);
        return false;
    }

    if (!m_focusedView) {
        setFocusedView(focusableViews.back());
        return true;
    }

    auto current = std::find(focusableViews.begin(), focusableViews.end(), m_focusedView);
    if (current == focusableViews.end() || current == focusableViews.begin()) {
        setFocusedView(focusableViews.back());
    } else {
        setFocusedView(*(--current));
    }
    return true;
}

void Context::forgetView(View *view) {
    if (!view) { return; }

    cancelInteractionInSubtree(view);

    if (isViewOrDescendantOf(m_hoveredView, view)) {
        View *previousHoveredView = m_hoveredView;
        m_hoveredView = nullptr;
        if (previousHoveredView->m_isHovered) {
            previousHoveredView->m_isHovered = false;
            previousHoveredView->hoverChanged(false);
        }
    }
    if (isViewOrDescendantOf(m_mouseCaptureView, view)) { m_mouseCaptureView = nullptr; }
    if (isViewOrDescendantOf(m_scrollGestureView, view)) { m_scrollGestureView = nullptr; }
    if (isViewOrDescendantOf(m_focusedView, view)) { setFocusedView(nullptr); }
    if (isViewOrDescendantOf(m_tooltipTargetView, view)) {
        m_tooltipTargetView = nullptr;
        hideTooltip();
    }
    m_drag->forgetView(view);
    for (auto &entry : m_touchPointers) {
        if (isViewOrDescendantOf(entry.second.target, view)) { entry.second.target = nullptr; }
        if (isViewOrDescendantOf(entry.second.hit, view)) { entry.second.hit = nullptr; }
    }
    for (OverlayFocusRestore &entry : m_overlayFocusRestore) {
        if (isViewOrDescendantOf(entry.previousFocus, view)) { entry.previousFocus = nullptr; }
    }
}

void Context::forgetViewInAllContexts(View *view) {
    for (Context *context : s_contexts) {
        if (context) { context->forgetView(view); }
    }
}

void Context::forgetFocusInAllContexts(View *view) {
    if (!view) { return; }
    for (Context *context : s_contexts) {
        if (context && context->m_focusedView == view) { context->setFocusedView(nullptr); }
    }
}

View *Context::hitTest(Point position) {
    layoutIfNeeded();
    // Overlays intercept events on top of root (the last one is the topmost).
    for (auto it = m_overlays.rbegin(); it != m_overlays.rend(); ++it) {
        if (View *hit = (*it)->hitTest(position)) { return hit; }
    }
    if (!m_rootView) { return nullptr; }
    return m_rootView->hitTest(position);
}

void Context::addOverlay(std::shared_ptr<View> overlay) {
    if (!overlay) { return; }
    // Before setContext: what the overlay shows may take the focus as it is attached (a menu does).
    m_overlayFocusRestore.push_back({overlay.get(), m_focusedView});
    overlay->m_superview = nullptr;
    overlay->setContext(this);
    overlay->layoutSetSize(m_viewportSize);
    overlay->setNeedsLayout();
    View &added = *overlay;
    m_overlays.push_back(std::move(overlay));
    m_animator->appeared(added, Animator::Change::Overlay, Animator::current());
    setNeedsRedraw();
}

void Context::requestRemoveOverlay(View *overlay) {
    if (!overlay) { return; }
    const auto asked = [overlay](const OverlayRemoval &removal) { return removal.overlay == overlay; };
    if (std::none_of(m_overlaysToRemove.begin(), m_overlaysToRemove.end(), asked)) {
        OverlayRemoval removal;
        removal.overlay = overlay;
        removal.transaction = Animator::current(); // kept until the overlay leaves: its completion waits
        m_overlaysToRemove.push_back(std::move(removal));
    }
    setNeedsRedraw();
}

std::vector<View *> Context::overlaysAbove(View *overlay) const {
    std::vector<View *> above;
    bool found = false;
    for (const auto &candidate : m_overlays) {
        if (found) { above.push_back(candidate.get()); }
        if (candidate.get() == overlay) { found = true; }
    }
    return above;
}

std::vector<View *> Context::layers() const {
    std::vector<View *> result;
    if (m_rootView) { result.push_back(m_rootView.get()); }
    for (const auto &overlay : m_overlays) {
        // An overlay on its way out is no longer part of the window: it goes at the next update.
        const auto asked = [&overlay](const OverlayRemoval &removal) { return removal.overlay == overlay.get(); };
        if (std::none_of(m_overlaysToRemove.begin(), m_overlaysToRemove.end(), asked)) {
            result.push_back(overlay.get());
        }
    }
    for (const auto &layer : m_passiveLayers) { result.push_back(layer.get()); }
    return result;
}

void Context::postDeferred(std::function<void()> task) {
    if (!task) { return; }
    m_deferredTasks.push_back(std::move(task));
}

void Context::flushOverlayRemovals() {
    if (m_overlaysToRemove.empty()) { return; }
    // Taken first: what loses or gets the focus below may ask for more removals.
    std::vector<OverlayRemoval> removals;
    removals.swap(m_overlaysToRemove);
    for (const OverlayRemoval &removal : removals) {
        View *overlay = removal.overlay;
        auto it = std::find_if(m_overlays.begin(), m_overlays.end(), [overlay](const std::shared_ptr<View> &candidate) {
            return candidate.get() == overlay;
        });
        // While it can still be drawn: what it looks like goes by its transition.
        if (it != m_overlays.end()) { m_animator->disappearing(**it, Animator::Change::Overlay, removal.transaction); }
        const bool focusWasInside = isViewOrDescendantOf(m_focusedView, overlay);
        forgetView(overlay);
        it = std::find_if(m_overlays.begin(), m_overlays.end(), [overlay](const std::shared_ptr<View> &candidate) {
            return candidate.get() == overlay;
        });
        if (it != m_overlays.end()) {
            (*it)->setContext(nullptr);
            (*it)->m_superview = nullptr;
            m_overlays.erase(it);
        }
        // Return the focus to the owner (the menu button / panel) unless the popup has handed it outside
        // by itself: a click elsewhere has already moved the focus — then it is left alone.
        auto restoreIt = std::find_if(
            m_overlayFocusRestore.begin(), m_overlayFocusRestore.end(),
            [overlay](const OverlayFocusRestore &entry) { return entry.overlay == overlay; }
        );
        if (restoreIt != m_overlayFocusRestore.end()) {
            View *previousFocus = restoreIt->previousFocus;
            m_overlayFocusRestore.erase(restoreIt);
            if ((focusWasInside || !m_focusedView) && previousFocus) { setFocusedView(previousFocus); }
        }
    }
}

void Context::removeAllOverlays() {
    for (const auto &overlay : m_overlays) {
        forgetView(overlay.get());
        overlay->setContext(nullptr);
    }
    m_overlays.clear();
    m_overlaysToRemove.clear();
    m_overlayFocusRestore.clear();
    m_focusScopes.clear();
    m_modals->clear();
}

View *Context::resolveTooltipTarget(View *view) const {
    for (View *current = view; current; current = current->getSuperview()) {
        if (!current->getTooltip().empty()) { return current; }
    }
    return nullptr;
}

void Context::updateTooltip(double deltaTime) {
    // The target is the nearest ancestor of the hovered view with a non-empty tooltip. During a drag
    // (mouse capture) tooltips are not shown.
    View *target = m_mouseCaptureView ? nullptr : resolveTooltipTarget(m_hoveredView);

    if (target != m_tooltipTargetView) {
        m_tooltipTargetView = target;
        m_tooltipElapsed = 0.0;
        hideTooltip();
        return;
    }
    if (!target || m_tooltipView) { return; } // no target or the bubble is already shown

    m_tooltipElapsed += deltaTime;
    if (m_tooltipElapsed < TOOLTIP_DELAY) { return; }

    // The bubble is a layer of the window: it points at the view where the view is seen.
    m_tooltipView = std::make_shared<Tooltip>(target->getTooltip(), target->convertToWindow(target->getWorldFrame()));
    addPassiveLayer(m_tooltipView);
}

void Context::hideTooltip() {
    m_tooltipElapsed = 0.0;
    if (!m_tooltipView) { return; }
    removePassiveLayer(m_tooltipView.get());
    m_tooltipView.reset();
}

void Context::addPassiveLayer(std::shared_ptr<View> layer) {
    layer->setContext(this);
    layer->layoutSetSize(m_viewportSize);
    layer->setNeedsLayout();
    View &added = *layer;
    m_passiveLayers.push_back(std::move(layer));
    m_animator->appeared(added, Animator::Change::Passive, Animator::current());
    setNeedsRedraw();
}

void Context::removePassiveLayer(View *layer) {
    const auto it =
        std::find_if(m_passiveLayers.begin(), m_passiveLayers.end(), [layer](const std::shared_ptr<View> &candidate) {
            return candidate.get() == layer;
        });
    if (it == m_passiveLayers.end()) { return; }
    m_animator->disappearing(**it, Animator::Change::Passive, Animator::current());
    (*it)->setContext(nullptr);
    m_passiveLayers.erase(it);
    setNeedsRedraw();
}

bool Context::dropFiles(std::vector<std::string> paths, Point position) {
    return m_drag->dropFiles(std::move(paths), position);
}

View *Context::focusTargetFor(View *target) const {
    for (View *view = target; view; view = view->getSuperview()) {
        if (view->canBecomeFocused()) { return view; }
    }
    return nullptr;
}

void Context::collectFocusableViews(View *view, std::vector<View *> &views) const {
    if (!view || !view->isShown() || !view->isEnabled() || !view->isUserInteractionEnabled() ||
        view->getOpacity() <= 0.f) {
        return;
    }

    if (view->canBecomeFocused()) { views.push_back(view); }
    for (const std::shared_ptr<View> &subview : view->getSubviews()) {
        collectFocusableViews(subview.get(), views);
    }
}

void Context::cancelInteractionInSubtree(View *view) {
    if (!view) { return; }
    view->interactionCancelled();
    for (const std::shared_ptr<View> &subview : view->getSubviews()) {
        cancelInteractionInSubtree(subview.get());
    }
}

View *Context::offerTouch(int pointerId, const PointerEvent &event, Point moved) {
    auto it = m_touchPointers.find(pointerId);
    if (it == m_touchPointers.end()) { return nullptr; }
    View *hit = it->second.hit;
    const bool atDown = moved.x == 0.f && moved.y == 0.f;
    if (!atDown) { it->second.offered = true; }
    // Nearest first: an inner scroll view that can go the way the finger went takes it before an
    // outer one; a row that only goes sideways leaves an up-and-down drag to the list around it.
    // Each view is asked in its own coordinates.
    const ResponderChain chain(hit);
    for (size_t index = 0; index < chain.views.size(); ++index) {
        View *view = chain.views[index];
        if (!view->isEnabled()) { continue; } // a disabled view takes no input
        if (view->keepsTouch()) { return nullptr; }
        PointerEvent offered = event;
        offered.position = chain.positionFor(index, event.position);
        offered.delta = chain.distanceFor(index, event.delta);
        if (!view->takesTouch(offered, chain.distanceFor(index, moved))) { continue; }
        // The views under the finger that had the press let go of it: no action on the release.
        if (!atDown) {
            for (size_t below = 0; below < index; ++below) { chain.views[below]->interactionCancelled(); }
        }
        it = m_touchPointers.find(pointerId);
        if (it != m_touchPointers.end()) {
            it->second.target = view;
            it->second.offered = true;
            it->second.taken = true;
        }
        return view;
    }
    return nullptr;
}

void Context::updateHeldTouches(double deltaTime) {
    if (m_touchPointers.empty()) { return; }
    std::vector<int> held;
    for (auto &entry : m_touchPointers) {
        PointerState &state = entry.second;
        // A finger that moved past the slop, or that a view took, is no long press.
        if (!state.pressed || state.held || state.offered || state.taken) { continue; }
        state.heldFor += deltaTime;
        if (state.heldFor < LONG_PRESS) { continue; }
        state.held = true;
        held.push_back(entry.first);
    }
    // After the loop: a handler may change the fingers.
    for (int pointerId : held) { holdTouch(pointerId); }
}

void Context::holdTouch(int pointerId) {
    auto it = m_touchPointers.find(pointerId);
    if (it == m_touchPointers.end()) { return; }
    View *hit = it->second.hit;
    // A view that works with the finger it was pressed with keeps it: no long press of a slider.
    for (View *view = hit; view != nullptr; view = view->getSuperview()) {
        if (view->isEnabled() && view->keepsTouch()) { return; }
    }
    PointerEvent event;
    event.type = PointerType::Touch;
    event.pointerId = pointerId;
    event.position = it->second.position;
    event.isPrimary = m_touchPointers.begin()->first == pointerId;
    event.clickCount = it->second.clickCount;

    const ResponderChain chain(hit); // holds the views until the taker is looked at below
    View *taker = nullptr;
    chain.dispatch(event, [&taker](View *view, PointerEvent &e) {
        if (!view->longPress(e)) { return false; }
        taker = view;
        return true;
    });
    const bool goesOn = taker != nullptr; // a view works with the held finger from here on
    if (!goesOn) {
        // No view does: the finger asks for the menu of what is under it, as the secondary
        // button of a mouse does.
        chain.dispatch(event, [&taker](View *view, PointerEvent &e) {
            if (!view->contextMenu(e)) { return false; }
            taker = view;
            return true;
        });
    }
    if (taker == nullptr) { return; } // a press that lasts: its release is still a click

    it = m_touchPointers.find(pointerId);
    if (it == m_touchPointers.end()) { return; }
    // What had the press lets go of it: no action on the release.
    if (View *pressed = it->second.target; pressed != nullptr && !(goesOn && pressed == taker)) {
        pressed->interactionCancelled();
        it = m_touchPointers.find(pointerId);
        if (it == m_touchPointers.end()) { return; }
    }
    it->second.offered = true; // no scroll view is offered it any more
    it->second.taken = true;   // it was no press: its release moves no focus
    if (goesOn) {
        it->second.target = taker->getContext() == this ? taker : nullptr;
    } else {
        it->second.target = nullptr;
        it->second.consumed = true; // the menu is open: the rest of the finger is nobody's
    }
}

bool Context::dispatchContextMenu(View *target, PointerEvent &event) {
    ResponderChain(target).dispatch(event, [](View *view, PointerEvent &e) { return view->contextMenu(e); });
    return event.isHandled;
}

void Context::updateHoveredView(Point position) {
    View *newHoveredView = hitTest(position);
    if (newHoveredView == m_hoveredView) { return; }

    if (m_hoveredView) {
        m_hoveredView->m_isHovered = false;
        m_hoveredView->hoverChanged(false);
    }
    m_hoveredView = newHoveredView;
    if (m_hoveredView) {
        m_hoveredView->m_isHovered = true;
        m_hoveredView->hoverChanged(true);
    }
}

void Context::dispatchPointerDown(View *target, PointerEvent &event) {
    ResponderChain(target).dispatch(event, [](View *view, PointerEvent &e) { return view->pointerDown(e); });
}

void Context::dispatchPointerUp(View *target, PointerEvent &event) {
    ResponderChain(target).dispatch(event, [](View *view, PointerEvent &e) { return view->pointerUp(e); });
}

void Context::dispatchPointerMove(View *target, PointerEvent &event) {
    ResponderChain(target).dispatch(event, [](View *view, PointerEvent &e) { return view->pointerMove(e); });
}

View *Context::dispatchScroll(View *target, ScrollEvent &event) {
    View *taker = nullptr;
    const ResponderChain chain(target); // holds the views until the taker is looked at below
    chain.dispatch(event, [&taker](View *view, ScrollEvent &e) {
        if (!view->scroll(e)) { return false; }
        taker = view;
        return true;
    });
    // The view may have left the tree with what it did: the swipe is nobody's then.
    return taker != nullptr && taker->getContext() == this ? taker : nullptr;
}

void Context::dispatchKeyDown(View *target, KeyEvent &event) {
    ResponderChain(target).dispatch(event, [](View *view, KeyEvent &e) { return view->keyDown(e); });
}

void Context::dispatchKeyUp(View *target, KeyEvent &event) {
    ResponderChain(target).dispatch(event, [](View *view, KeyEvent &e) { return view->keyUp(e); });
}

} // namespace PandaUI
