#pragma once

#include "PandaUI/Core/Appearance.hpp"
#include "PandaUI/Core/Style.hpp"

#include "PandaUI/Elements/ScrollView.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace PandaUI {

// Opaque handle of a tree item (for example, an Entity). In TreeDataSource callbacks it is always non-null:
// the single tree root is obtained through rootItem(). TreeView does NOT store the structure — the items
// are owned by the application (single source of truth), while expansion/selection are keyed by item
// identity and survive reloadData().
using TreeItem = void *;

// Hierarchical data source (NSOutlineView style, but with a single explicit root — without a
// null sentinel). The tree is a projection of the application model.
struct TreeDataSource {
    std::function<TreeItem()> rootItem;                          // the single root (not null)
    std::function<int(TreeItem item)> numberOfChildren;          // number of children of item (item != null)
    std::function<TreeItem(TreeItem item, int index)> childAt;   // index-th child of item (item != null)
    std::function<std::shared_ptr<View>()> cellForReuse;         // create an empty content cell
    std::function<void(View &cell, TreeItem item, int depth)> configureCell; // bind the data
    // opt.: the name of the item — the label of the drag "ghost" and what the row goes by for a UI
    // test (Core/Accessibility.hpp); a row that is out of sight is found by it.
    std::function<std::string(TreeItem item)> titleForItem;
    std::function<std::uint64_t(TreeItem item)> idForItem;       // opt.: item id → payload.items (external drop targets)
    // opt.: the payload of a drag of items (the selection, or the row under the pointer) in place of
    // the drag type and the ids — for a payload whose type depends on what is dragged (files of
    // several kinds); false — these items are not dragged. The source of the payload is the tree, and
    // it reparents only a payload of its own drag type.
    std::function<bool(DragPayload &payload, const std::vector<TreeItem> &items)> fillDragPayload;
};

enum class TreeSelectionMode {
    None,     // rows cannot be selected
    Single,   // at most one selected row
    Multiple, // ⌘/Ctrl-click toggles within the set
};

// Scrollable tree with virtualization: the expanded visible items are unrolled into a flat list of
// uniform height, and only the rows within the window (+buffer) actually exist — the rest are in the pool.
// Drag-and-drop reparent is handed to the application as an intent (canMove/onMove): TreeView mutates
// nothing itself; the application changes the model and calls reloadData().
// A click on an arrow and the arrow keys open and close a row by the animation of the appearance:
// the rows under it are uncovered and covered, the rows below move. setExpanded and reloadData
// change the rows at once — or by the animate() they are called in.
// The look of a tree: the indents and the disclosure chevron, the selection and hover plates, the
// drop target border, how the rows open. The row height is setRowHeight.
struct TreeViewAppearance {
    float basePadLeft = 8.f;
    float indent = 16.f;
    float disclosureSize = 12.f; // the width of the arrow (and click) zone
    float labelGap = 4.f;
    float rowPaddingRight = 12.f;
    float rowRadius = 0.f; // row selection — no rounding
    ThemeColor chevron = ThemeColor::textDim; // the soft selection does not invert it
    float chevronLong = 3.4f;
    float chevronShort = 1.8f;
    float chevronThickness = 1.6f;
    ThemeColor selection = ThemeColor::selection; // when the tree is focused
    ThemeColor selectionInactive = ThemeColor::selectionInactive;
    ThemeColor hover = ThemeColor::rowHover;
    LayerImage selectionImage;
    ThemeColor dropBorder = ThemeColor::accent; // "drop into this node"
    float dropBorderWidth = 1.5f;
    Animation animation = Motion::standard; // the rows opening and closing under a row
};

class TreeView : public ScrollView {
public:
    using SelectionChangedCallback = std::function<void(TreeView &)>;
    // The menu of an item (null — of the empty area) was asked for at this position of the
    // window: where to show it.
    using ContextMenuCallback = std::function<void(TreeView &, TreeItem item, Point windowPosition)>;
    using CanMoveCallback = std::function<bool(const std::vector<TreeItem> &items, TreeItem newParent)>;
    using MoveCallback = std::function<void(const std::vector<TreeItem> &items, TreeItem newParent)>;

    TreeView();
    ~TreeView() override;

    // The look of the trees created from now on (Appearance.hpp).
    static TreeViewAppearance &defaultAppearance();
    void setAppearance(const TreeViewAppearance &appearance);
    const TreeViewAppearance &appearance() const {
        return m_appearance;
    }

    void setDataSource(TreeDataSource dataSource);
    void reloadData(); // re-read the structure from the data source (after model changes)

    // Row height (30 by default), uniform for all rows. It may change while the tree shows its
    // data — a list zoomed by the user: the row at the top stays where it is.
    void setRowHeight(float height);
    float rowHeight() const {
        return m_rowHeight;
    }
    // Binds the row of the item again while it is on screen (its data changed: a picture that
    // arrived); nothing for an item out of sight — its row is bound when it comes in.
    void reconfigureItem(TreeItem item);

    // Expansion — UI state keyed by item identity.
    void setExpanded(TreeItem item, bool expanded);
    bool isExpanded(TreeItem item) const;
    // Every expanded item, and all of them at once: what a view keeps of a tree when it shows
    // another model, and gives back when it shows this one again.
    std::vector<TreeItem> expandedItems() const;
    void setExpandedItems(const std::vector<TreeItem> &items);
    // The item and every item under it open or close — Alt (Option) with a click on the arrow or
    // with ←/→, as in the Finder.
    void setBranchExpanded(TreeItem item, bool expanded);

    // Selection — by item identity.
    void setSelectionMode(TreeSelectionMode mode);
    TreeSelectionMode selectionMode() const {
        return m_selectionMode;
    }
    TreeItem selectedItem() const {
        return m_selection.empty() ? nullptr : m_selection.front();
    }
    const std::vector<TreeItem> &selectedItems() const {
        return m_selection;
    }
    bool isSelected(TreeItem item) const;
    void setSelectedItem(TreeItem item);
    void setSelectedItems(const std::vector<TreeItem> &items); // programmatic multi-selection (no onSelectionChanged)
    // Scrolls the row of the item into view when it is outside the window; a visible row stays
    // put. The item has to be visible in the tree (its ancestors expanded — the application does
    // that, it knows the structure); applied in the next update, after the flat list is rebuilt
    // and the tree has a size, so it may follow setExpanded and reloadData in the same frame.
    void revealItem(TreeItem item);
    // "Here it is": reveals the item and blinks its row for a moment. The selection is not
    // touched — the answer to "where does this reference point", not a navigation.
    void flashItem(TreeItem item);
    // The item whose row is at a point of the content, in sight or not (the indexPathForRow(at:)
    // of a UITableView); null — none is there: below the last row. A point of the window has to be
    // over the tree first (pointInside).
    TreeItem itemAt(Point point) const;
    // The frame of the row of an item in the content, in sight or not (the rectForRow(at:) of a
    // UITableView); a zero one — the item has no row: it is in a closed one, or not of this tree.
    // In the window, for a popover that opens at the row: convertRectToView.
    Rect frameForItem(TreeItem item) const;
    // The row a drag of another source would drop into wears the drop border (its own drag shows
    // its target itself); null — none.
    void setDropHighlightItem(TreeItem item);
    TreeItem dropHighlightItem() const;
    void setOnSelectionChanged(SelectionChangedCallback callback);
    void setOnContextMenu(ContextMenuCallback callback);
    // A double click on a row (not on its arrow): "open this" — what it means is the
    // application's (the Hierarchy moves the camera to the entity).
    void setOnItemActivated(std::function<void(TreeView &, TreeItem item)> callback);

    // Drag-and-drop reparent within the tree. Applying it to the model is up to the application.
    void setCanMove(CanMoveCallback callback);
    void setOnMove(MoveCallback callback);
    // The payload.type tag of the dragged nodes (compatibility key for external drop targets, e.g.
    // a reference field in the inspector). "treeview.nodes" by default; Hierarchy sets, e.g., "entity".
    void setDragType(std::string type);
    const std::string &dragType() const {
        return m_dragType;
    }

    void update(double deltaTime) override;
    bool keyDown(KeyEvent &event) override;     // ↑/↓ — navigation, ←/→ — collapse/expand (Alt: the branch), Shift+↑/↓ — range
    bool pointerDown(PointerEvent &event) override; // click on an empty area (not on a row) — clear the selection
    bool contextMenu(PointerEvent &event) override; // the menu of the empty area (the rows answer for themselves)

    bool canAcceptDrop(const DragInfo &drag) override;
    void dragUpdated(const DragInfo &drag) override;
    void dragExited() override;
    bool performDrop(const DragInfo &drag) override;

    // The value is the number of rows the tree unrolls now, in sight or not.
    void describeAccessibility(Accessibility &accessibility) const override;
    bool revealAccessibilityElement(const std::string &name) override;

protected:
    void focusChanged(bool focused) override; // active/inactive selection color
    void themeChanged() override;             // clears the reuse pool (old theme colors)

private:
    class TreeRow;
    friend class TreeRow;

    // Flat visible item: an expanded subtree unrolled into a linear list of uniform height.
    struct FlatItem {
        TreeItem item;
        int depth;
        bool expandable;
    };

    struct DropTarget {
        bool valid = false;
        TreeItem parent = nullptr; // new parent (nullptr — the root)
        int flatIndex = -1;        // target row for the highlight (or -1)
    };

    void rebuildFlat();                  // rebuild m_flat from the data source + m_expanded (O(visible))
    void flatten(TreeItem item, int depth);
    void updateVisibleRows(bool forceRebind); // virtualization: realize only the visible rows
    // The list is rebuilt in the next update — asked inside an animate(), as a part of it.
    void requestRebuild();
    // The rebuild inside an animate(): the rows of the items that stay keep their views and go to
    // their new places, the rows that go are covered, the rows that come are uncovered.
    void rebuildRowsAnimated();
    void bindRow(TreeRow &row, int flatIndex); // the row shows the item at the index, at its place
    std::shared_ptr<TreeRow> acquireRow();
    void recycle(const std::shared_ptr<TreeRow> &row);
    bool viewportChanged() const;

    int flatIndexOf(TreeItem item) const;
    int subtreeEndIndex(int flatIndex) const; // last index of the subtree of row flatIndex

    void handleRowClicked(TreeItem item, bool additive, bool range);
    void handleDisclosureClicked(TreeItem item, bool wholeBranch);
    bool handleContextMenu(TreeItem item, Point windowPosition); // false — the tree has no menu
    void applySelectionToVisible();
    void selectSingle(TreeItem item);                   // select exactly one + make it the cursor/anchor + reveal it
    void selectRange(TreeItem anchor, TreeItem target); // select a range in the flat list [anchor..target]
    TreeItem currentItem() const;                       // keyboard cursor (or the first selected item)
    void moveCursor(int delta, bool extend);            // ↑/↓ (extend=Shift extends the range from the anchor)
    void collapseOrMoveToParent();                      // ←
    void expandOrMoveToChild();                         // →
    Rect rowFrame(int flatIndex) const;                 // in the content

    std::string beginItemDrag(TreeItem item);
    std::vector<std::uint64_t> dragItemIds() const; // ids of the dragged nodes → payload.items
    int flatIndexAt(float y) const; // the row at a height of the content; -1 — below the last one, or above the first
    DropTarget computeDropTarget(Point point) const;
    void applyDropHighlight(int flatIndex);
    void updateDropForCursor(); // where the content is under the cursor now
    void clearDrag();

    TreeViewAppearance m_appearance;
    TreeDataSource m_dataSource;
    std::vector<FlatItem> m_flat;            // flat visible list (cache; rebuilt on structural changes)
    std::unordered_set<TreeItem> m_expanded; // expanded items
    std::vector<TreeItem> m_selection;       // selected items
    TreeItem m_anchorItem = nullptr;         // range anchor (Shift selection)
    TreeItem m_cursorItem = nullptr;         // keyboard navigation cursor
    TreeItem m_pendingReveal = nullptr;      // revealItem: scrolled to in update, once the rows are rebuilt
    TreeItem m_flashItem = nullptr;          // flashItem: the row that blinks
    double m_flashElapsed = 0.0;
    bool m_flashOn = false;                  // the blink is in its lit phase
    bool showsSelected(TreeItem item) const; // selected, or lit by the blink

    std::unordered_map<int, std::shared_ptr<TreeRow>> m_visibleRows; // flatIndex → realized row
    std::vector<std::shared_ptr<TreeRow>> m_recyclePool;

    TreeSelectionMode m_selectionMode = TreeSelectionMode::Single;
    SelectionChangedCallback m_onSelectionChanged;
    ContextMenuCallback m_onContextMenu;
    std::function<void(TreeView &, TreeItem)> m_onItemActivated;
    CanMoveCallback m_canMove;
    MoveCallback m_onMove;

    bool m_needsRebuild = true; // rebuild the flat list and rebind
    bool m_rebuildPosted = false; // a rebuild asked for inside an animate() waits for the next update
    float m_lastOffsetY = -1.f;
    Size m_lastViewport = Size(-1.f, -1.f);
    float m_rowHeight = 30.f; // row height (uniform); changed through setRowHeight

    // Drag-and-drop.
    std::string m_dragType = "treeview.nodes"; // payload.type of the dragged nodes
    std::vector<TreeItem> m_dragItems;
    int m_dropHighlightIndex = -1;
    TreeItem m_springItem = nullptr; // collapsed item under the cursor — auto-expands on a timer
    double m_springElapsed = 0.0;
    bool m_dragInside = false; // the cursor is over the tree → auto-scroll near the edges
    Point m_lastDragCursor;
};

} // namespace PandaUI
