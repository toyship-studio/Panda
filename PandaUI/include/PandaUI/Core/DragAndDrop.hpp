#pragma once

#include "PandaUI/Core/Base.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace PandaUI {

class View;

// Drag payload. PandaUI does not interpret it:
//  type      — the application tag and the compatibility KEY ("treeview.nodes", "asset.texture",
//              "entity", "tabview.tab", ...): the drop target decides by it in canAcceptDrop whether
//              to accept the drop;
//  items     — ids of the dragged elements (multi-selection natively; single = one element).
//              The application interprets the ids by type (asset id, entity id, tab index/handle);
//  files     — of the type "files": the paths of files dropped onto the window from the file
//              manager (Context::dropFiles; no source in the UI);
//  source    — the source widget: identity (reparent only within its own tree, moving tabs between
//              bars) and callbacks; the owner of the payload data is the source, it lives during
//              the drag;
//  ghostText — an optional caption of the "ghost" at the cursor during the drag.
struct DragPayload {
    std::string type;
    std::vector<std::uint64_t> items;
    std::vector<std::string> files;
    void *source = nullptr;
    std::string ghostText;
};

// Information the drop target receives: what is being dragged and where the cursor is.
struct DragInfo {
    DragPayload payload;
    Point position; // in the window, as that of an event (PointerEvent)
    // In the coordinates of a view — the target asks for itself (the location(in:) of a
    // UIDropSession); null — in those of the window.
    Point locationInView(const View *view) const;
};

} // namespace PandaUI
