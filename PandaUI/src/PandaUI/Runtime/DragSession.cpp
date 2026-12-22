#include "PandaUI/Runtime/DragSession.hpp"

#include "PandaUI/Core/View.hpp"
#include "PandaUI/Elements/DragGhost.hpp"
#include "PandaUI/Runtime/Context.hpp"

#include <utility>

namespace PandaUI {

namespace {

    constexpr float DRAG_THRESHOLD = 5.f; // how far the pressed pointer moves, in points, before a drag starts

    // A position of the window counted from the top left corner of the view, in the coordinates
    // the view works in.
    Point localPosition(const View &view, Point windowPosition) {
        const Point position = view.convertFromWindow(windowPosition);
        const Rect frame = view.getWorldFrame();
        return Point(position.x - frame.origin.x, position.y - frame.origin.y);
    }

    bool isViewOrDescendantOf(const View *target, const View *root) {
        for (const View *view = target; view != nullptr; view = view->getSuperview()) {
            if (view == root) { return true; }
        }
        return false;
    }

} // namespace

DragSession::DragSession(Context &context)
    : m_context(context) {}

bool DragSession::moved(Point position, View *pressedView) {
    if (!m_active) {
        if (pressedView == nullptr) { return false; }
        const float dx = position.x - m_downPosition.x;
        const float dy = position.y - m_downPosition.y;
        if (dx * dx + dy * dy < DRAG_THRESHOLD * DRAG_THRESHOLD) { return false; }
        begin(position, pressedView);
        if (!m_active) { return false; }
    }
    update(position);
    return true;
}

bool DragSession::released(Point position) {
    if (!m_active) { return false; }
    finish(position, true);
    return true;
}

void DragSession::cancel() {
    if (!m_active) { return; }
    finish(m_context.getMousePosition(), false);
}

void DragSession::forgetView(View *view) {
    if (isViewOrDescendantOf(m_target, view)) { m_target = nullptr; }
}

void DragSession::begin(Point position, View *pressedView) {
    // A view that prepares a drag may rebuild what it stands in (a tree, its rows): the pressed
    // view is held until it is told to let go.
    const std::shared_ptr<View> pressed = pressedView->weak_from_this().lock();
    // The source is the first view, from the pressed one up, whose prepareDrag gives a payload.
    for (View *view = pressedView; view != nullptr; view = view->getSuperview()) {
        if (!view->isEnabled()) { continue; }
        DragPayload payload;
        if (!view->prepareDrag(payload, localPosition(*view, m_downPosition))) { continue; }

        m_active = true;
        m_payload = std::move(payload);
        m_target = nullptr;
        // What was pressed is pressed no more: the release will be the drop, not its click.
        if (pressed && pressed->getContext() == &m_context) { pressed->interactionCancelled(); }

        if (!m_payload.ghostText.empty()) {
            m_ghost = std::make_shared<DragGhost>(m_payload.ghostText);
            m_ghost->setCursorPosition(position);
            m_context.addPassiveLayer(m_ghost);
        }
        m_context.setNeedsRedraw();
        return;
    }
}

void DragSession::update(Point position) {
    if (m_ghost) { m_ghost->setCursorPosition(position); }

    View *target = findDropTarget(m_context.viewAt(position), position);
    if (target != m_target) {
        if (m_target) { m_target->dragExited(); }
        m_target = target;
        if (m_target) { m_target->dragEntered(makeInfo(m_target, position)); }
    }
    if (m_target) { m_target->dragUpdated(makeInfo(m_target, position)); }
    m_context.setNeedsRedraw();
}

void DragSession::finish(Point position, bool drop) {
    // The state is reset before the callbacks: performDrop may delete views, and a view that leaves
    // the tree may cancel the drag — that would come back here.
    View *target = m_target;
    const DragInfo info = makeInfo(target, position);
    m_target = nullptr;
    m_active = false;
    m_payload = {};
    if (m_ghost) {
        m_context.removePassiveLayer(m_ghost.get());
        m_ghost.reset();
    }

    if (target && drop) { target->performDrop(info); }
    if (target) { target->dragExited(); }
    m_context.setNeedsRedraw();
}

bool DragSession::dropFiles(std::vector<std::string> paths, Point position) {
    DragInfo info;
    info.payload.type = "files";
    info.payload.files = std::move(paths);
    for (View *view = m_context.viewAt(position); view != nullptr; view = view->getSuperview()) {
        info.position = view->convertFromWindow(position);
        info.localPosition = localPosition(*view, position);
        if (!view->isEnabled() || !view->canAcceptDrop(info)) { continue; }
        view->performDrop(info);
        m_context.setNeedsRedraw();
        return true;
    }
    return false;
}

View *DragSession::findDropTarget(View *hit, Point position) const {
    for (View *view = hit; view != nullptr; view = view->getSuperview()) {
        if (view->isEnabled() && view->canAcceptDrop(makeInfo(view, position))) { return view; }
    }
    return nullptr;
}

DragInfo DragSession::makeInfo(View *target, Point windowPosition) const {
    DragInfo info;
    info.payload = m_payload;
    info.position = windowPosition;
    if (target) {
        info.position = target->convertFromWindow(windowPosition);
        info.localPosition = localPosition(*target, windowPosition);
    }
    return info;
}

} // namespace PandaUI
