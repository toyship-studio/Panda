#pragma once

#include "PandaUI/Core/DragAndDrop.hpp"

#include <memory>
#include <string>
#include <vector>

namespace PandaUI {

class Context;
class DragGhost;
class View;

// Drag and drop of a context, with the mouse. A press that moves past a threshold becomes a drag
// when a view, from the pressed one up, gives a payload (View::prepareDrag). While it lasts, the
// nearest view under the pointer that accepts the payload (View::canAcceptDrop) is its target and
// hears dragEntered / dragUpdated / dragExited; the release drops the payload on it
// (View::performDrop), Escape ends the drag with no drop. The payload holds the drag, the views
// do not: its source and its target may leave the tree while it goes on (a tree that rebuilds its
// rows as it springs open).
class DragSession final {
public:
    explicit DragSession(Context &context);

    bool isActive() const {
        return m_active;
    }
    // A press came down: where a drag starts from.
    void pressed(Point position) {
        m_downPosition = position;
    }
    // The pressed pointer moved; `pressedView` has its press. true — the move is of a drag: of the
    // one that is on, or of one this move started.
    bool moved(Point position, View *pressedView);
    // The pointer was released. true — that ended a drag: the payload was dropped on its target.
    bool released(Point position);
    // Ends the drag with no drop.
    void cancel();
    // A view leaves the tree: the drag goes on without it.
    void forgetView(View *view);
    // Files dropped onto the window from outside (Context::dropFiles): a drop with no drag before it.
    bool dropFiles(std::vector<std::string> paths, Point position);

private:
    void begin(Point position, View *pressedView);
    void update(Point position);
    void finish(Point position, bool drop);
    View *findDropTarget(View *hit, Point position) const;
    DragInfo makeInfo(View *target, Point windowPosition) const;

    Context &m_context;
    Point m_downPosition;
    bool m_active = false;
    DragPayload m_payload;
    View *m_target = nullptr;
    std::shared_ptr<DragGhost> m_ghost; // the caption at the cursor (DragPayload::ghostText)
};

} // namespace PandaUI
