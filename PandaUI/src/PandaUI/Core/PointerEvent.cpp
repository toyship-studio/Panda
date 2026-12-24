#include "PandaUI/Core/PointerEvent.hpp"

#include "PandaUI/Core/DragAndDrop.hpp"
#include "PandaUI/Core/View.hpp"

namespace PandaUI {

namespace {

    // A place in the window in the coordinates of a view; null — of the window itself.
    Point inView(Point position, const View *view) {
        return view != nullptr ? view->convertPointFromView(position, nullptr) : position;
    }

} // namespace

Point PointerEvent::locationInView(const View *view) const {
    return inView(position, view);
}

Point PointerEvent::previousLocationInView(const View *view) const {
    return inView(Point(position.x - delta.x, position.y - delta.y), view);
}

Point ScrollEvent::locationInView(const View *view) const {
    return inView(position, view);
}

Point DragInfo::locationInView(const View *view) const {
    return inView(position, view);
}

} // namespace PandaUI
