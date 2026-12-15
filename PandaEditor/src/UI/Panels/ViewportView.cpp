#include "UI/Panels/ViewportView.hpp"

#include <Foundation/PlatformDetection.hpp>
#include <PandaEditorKit/Widgets/Typography.hpp>

#include <algorithm>
#include <cmath>

namespace Editor {

using namespace PandaUI;

namespace {
    constexpr float CLICK_SLOP = 4.f; // offset (px) beyond which an LMB press is a drag, not a click pick
} // namespace

ViewportView::ViewportView(ViewportViewOutput *output)
    : m_output(output) {
    setFocusable(true); // focus on click → the 1/2/3 keys work
    setBackgroundColor(ThemeColor::windowBackground);
    layout().setFlexGrow(1.f);
    layout().setFlexDirection(FlexDirection::Column);
    layout().setJustifyContent(Justify::Center);
    layout().setAlignItems(Align::Center);

    // The Scene surface: the frame the engine renders, as a texture. Stretched over the whole
    // view; it does not intercept clicks (ViewportView itself catches them for picking).
    m_sceneImage = std::make_shared<ImageView>();
    m_sceneImage->setUserInteractionEnabled(false);
    // The FBO is rendered exactly at the panel size/aspect (syncExternalFrame) → Stretch = 1:1,
    // independent of the texture size (frozen at wrap). Fill (aspect-fill) would distort here when the
    // panel is resized.
    m_sceneImage->setContentMode(ImageContentMode::Stretch);
    m_sceneImage->layout().setPositionType(PositionType::Absolute);
    m_sceneImage->layout().setPosition(Edge::Left, Length::points(0.f));
    m_sceneImage->layout().setPosition(Edge::Top, Length::points(0.f));
    m_sceneImage->layout().setPosition(Edge::Right, Length::points(0.f));
    m_sceneImage->layout().setPosition(Edge::Bottom, Length::points(0.f));
    addSubview(m_sceneImage);

    m_placeholder = std::make_shared<Label>("3D viewport");
    m_placeholder->setFont(Typo::Caption);
    m_placeholder->setTextRole(TextRole::Dim);
    m_placeholder->setUserInteractionEnabled(false);
    addSubview(m_placeholder);

    // Rubber-band selection marquee: absolute, semi-transparent gray, above the scene, does not
    // intercept clicks.
    m_marquee = std::make_shared<Panel>();
    m_marquee->setUserInteractionEnabled(false);
    m_marquee->layout().setPositionType(PositionType::Absolute);
    m_marquee->setBackgroundColor(Color(0x64646466));
    hideMarquee();
    addSubview(m_marquee);
}

void ViewportView::setSceneTexture(TextureHandle texture, bool flipVertical) {
    m_sceneImage->setTexture(texture);
    m_sceneImage->setFlipVertical(flipVertical);
    const bool hasTexture = texture.isValid();
    m_placeholder->setHidden(hasTexture);
    m_placeholder->layout().setDisplay(hasTexture ? Display::None : Display::Flex);
}

SceneNavigation ViewportView::takeNavigation() {
    SceneNavigation navigation;
    navigation.forward = m_heldForward;
    navigation.backward = m_heldBackward;
    navigation.left = m_heldLeft;
    navigation.right = m_heldRight;
    navigation.blocked = m_shiftHeld || m_controlHeld;
    navigation.rotate = m_rotate;
    navigation.otherWay = m_altHeld;
    navigation.orbit = m_orbit;
    navigation.zoom = m_zoom;
    m_rotate = Point();
    m_orbit = Point();
    m_zoom = 0.f;
    return navigation;
}

namespace {

    // The primary key of the shortcuts: ⌘ on macOS, Ctrl elsewhere (UI/Commands.hpp, "primary").
    template<typename Event>
    bool isPrimaryHeld(const Event &event) {
#ifdef PLATFORM_MACOS
        return event.isSuperDown;
#else
        return event.isControlDown;
#endif
    }

} // namespace

ScenePointer ViewportView::takePointer() {
    ScenePointer pointer;
    pointer.position = m_pointer;
    pointer.local = toLocal(m_pointer);
    pointer.hovered = isHovered();
    pointer.leftDown = m_leftDown;
    pointer.leftPressed = m_leftPressed;
    pointer.snap = m_primaryHeld;
    m_leftPressed = false;
    return pointer;
}

bool ViewportView::pointerDown(PointerEvent &event) {
    if (Context *context = getContext()) { context->setFocusedView(this); } // focus → gizmo keys/camera
    m_pointer = event.position;
    m_primaryHeld = isPrimaryHeld(event);
    if (event.button == PointerButton::Right) {
        m_rightDown = true; // the drag rotates the camera (captured: the moves come until the release)
        return true;
    }
    if (event.button != PointerButton::Left) { return false; }
    // Alt and the left button go round the pivot, as in other editors: not a press of the gizmo,
    // of a tool or of the selection (captured: the moves come until the release).
    if (event.isAltDown && !m_gizmoActive && !m_toolCapture) {
        m_orbitDown = true;
        return true;
    }
    m_leftDown = true;
    m_leftPressed = true;
    if (m_gizmoActive || m_toolCapture) {
        return true; // the gizmo / the viewport tool reads the pointer (takePointer): no rect-select, but captured for the release
    }
    m_pressed = true;
    m_dragging = false;
    m_pressPosition = event.position;
    m_pressFrame = getWorldFrame();
    m_dragAdditive = event.isShiftDown || event.isControlDown || event.isSuperDown;
    // The press picks what is under the pointer (a degenerate rectangle): the selection answers at
    // once. A press that never leaves the click slop stays that — one entity.
    const Point local = toLocal(m_pressPosition);
    m_output->viewportViewDidRectSelect(local, local, m_dragAdditive, RectSelectPhase::Stretch);
    return true; // capture: move/up are caught for the rectangle
}

bool ViewportView::dropGestureIfFrameChanged() {
    const Rect frame = getWorldFrame();
    if (frame.origin.x == m_pressFrame.origin.x && frame.origin.y == m_pressFrame.origin.y &&
        frame.size.width == m_pressFrame.size.width && frame.size.height == m_pressFrame.size.height) {
        return false;
    }
    hideMarquee();
    m_pressed = false;
    m_dragging = false;
    m_output->viewportViewDidRectSelect(Point(), Point(), m_dragAdditive, RectSelectPhase::Drop);
    return true;
}

bool ViewportView::pointerMove(PointerEvent &event) {
    m_pointer = event.position;
    m_primaryHeld = isPrimaryHeld(event);
    if (m_rightDown) {
        m_rotate.x += event.delta.x;
        m_rotate.y += event.delta.y;
        m_altHeld = event.isAltDown;
        return true;
    }
    if (m_orbitDown) {
        m_orbit.x += event.delta.x;
        m_orbit.y += event.delta.y;
        return true;
    }
    if (!m_pressed) { return false; } // a hover: the pointer is recorded for the gizmo and the tools
    if (dropGestureIfFrameChanged()) { return true; }
    if (!m_dragging && std::abs(event.position.x - m_pressPosition.x) <= CLICK_SLOP &&
        std::abs(event.position.y - m_pressPosition.y) <= CLICK_SLOP) {
        return true; // still a click: the hand trembles, the pick of the press stands
    }
    m_dragging = true; // past the slop the press is a rectangle, also when it comes back
    positionMarquee(m_pressPosition, event.position);
    m_output->viewportViewDidRectSelect(
        toLocal(m_pressPosition), toLocal(event.position), m_dragAdditive, RectSelectPhase::Stretch
    );
    return true;
}

bool ViewportView::pointerUp(PointerEvent &event) {
    m_pointer = event.position;
    m_primaryHeld = isPrimaryHeld(event);
    if (event.button == PointerButton::Right) {
        m_rightDown = false;
        return true;
    }
    if (event.button != PointerButton::Left) { return false; }
    if (m_orbitDown) {
        m_orbitDown = false;
        return true;
    }
    m_leftDown = false;
    if (m_pressed && !dropGestureIfFrameChanged()) {
        hideMarquee();
        // A click ends where it was pressed: the pick of the press is the selection.
        const Point start = toLocal(m_pressPosition);
        m_output->viewportViewDidRectSelect(
            start, m_dragging ? toLocal(event.position) : start, m_dragAdditive, RectSelectPhase::Commit
        );
        m_pressed = false;
        m_dragging = false;
    }
    return true;
}

bool ViewportView::scroll(ScrollEvent &event) {
    if (event.magnification != 0.f) {
        m_zoom += event.magnification * 12.f; // a pinch moves the camera like the wheel: a notch per 8% of it
    } else if (event.isTrackpad) {
        // The two-finger gesture rotates (the scale of the former Input path: scroll units × 40).
        m_rotate.x += event.delta.x * 40.f;
        m_rotate.y += event.delta.y * 40.f;
        m_altHeld = event.isAltDown;
    } else {
        m_zoom += event.delta.y; // the wheel zooms, in notches
    }
    return true;
}

Point ViewportView::toLocal(Point screenPoint) const {
    const Rect wf = getWorldFrame();
    return Point(screenPoint.x - wf.origin.x, screenPoint.y - wf.origin.y);
}

void ViewportView::positionMarquee(Point startScreen, Point currentScreen) {
    const Rect wf = getWorldFrame();
    const float x = std::min(startScreen.x, currentScreen.x) - wf.origin.x;
    const float y = std::min(startScreen.y, currentScreen.y) - wf.origin.y;
    const float w = std::abs(currentScreen.x - startScreen.x);
    const float h = std::abs(currentScreen.y - startScreen.y);
    m_marquee->layout().setPosition(Edge::Left, Length::points(x));
    m_marquee->layout().setPosition(Edge::Top, Length::points(y));
    m_marquee->layout().setSize({w, h});
    m_marquee->setHidden(false);
    m_marquee->layout().setDisplay(Display::Flex);
}

void ViewportView::hideMarquee() {
    m_marquee->setHidden(true);
    m_marquee->layout().setDisplay(Display::None);
}

bool ViewportView::keyDown(KeyEvent &event) {
    m_shiftHeld = event.isShiftDown;
    m_controlHeld = event.isControlDown;
    m_primaryHeld = isPrimaryHeld(event); // pressed during a drag that stands still: the steps begin
    switch (event.key) {
        // The flight keys are held state, not commands (UI/Commands.hpp): they are recorded, not
        // consumed, so a command on the same key still runs. With a command modifier the key IS
        // a command (⌘D duplicates, ⌘A selects all): the camera stays where it is.
        case Key::W:
        case Key::S:
        case Key::A:
        case Key::D:
            if (event.isSuperDown || event.isControlDown || event.isAltDown) { return false; }
            (event.key == Key::W ? m_heldForward : event.key == Key::S ? m_heldBackward : event.key == Key::A ? m_heldLeft : m_heldRight) = true;
            return false;
        default: return false; // the rest → the commands of the editor
    }
}

bool ViewportView::keyUp(KeyEvent &event) {
    m_shiftHeld = event.isShiftDown;
    m_controlHeld = event.isControlDown;
    m_primaryHeld = isPrimaryHeld(event);
    switch (event.key) {
        case Key::W: m_heldForward = false; break;
        case Key::S: m_heldBackward = false; break;
        case Key::A: m_heldLeft = false; break;
        case Key::D: m_heldRight = false; break;
        default: break;
    }
    return false;
}

void ViewportView::focusChanged(bool focused) {
    if (focused) { return; }
    // The releases of the keys held when the focus left will not come here.
    m_heldForward = m_heldBackward = m_heldLeft = m_heldRight = false;
    m_shiftHeld = m_controlHeld = m_primaryHeld = false;
}

} // namespace Editor
