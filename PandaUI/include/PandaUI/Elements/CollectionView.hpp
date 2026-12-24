#pragma once

#include "PandaUI/Core/Appearance.hpp"

#include "PandaUI/Elements/CollectionViewLayout.hpp"
#include "PandaUI/Elements/ScrollView.hpp"

#include <functional>
#include <memory>
#include <unordered_map>
#include <vector>

namespace PandaUI {

// CollectionView data source (in the spirit of the UIKit data source).
//  - numberOfItems: how many items there are in total;
//  - cellForReuse:  create an EMPTY cell content (called only when the reuse pool is empty);
//  - configureCell: bind the data to the cell for an index (called on show and on reuse —
//                   must set the content completely, since the cell may have shown another item).
struct CollectionViewDataSource {
    std::function<int()> numberOfItems;
    std::function<std::shared_ptr<View>()> cellForReuse;
    std::function<void(View &cell, int index)> configureCell;
    // The name of an item (optional): what its cell goes by for a UI test (Core/Accessibility.hpp);
    // a cell that is out of sight is found by it.
    std::function<std::string(int index)> titleForItem;
    // Drag source (optional): canDragItem(index) allows dragging a cell; fillDragPayload receives
    // the dragged indices (the whole multi-selection if the cell is part of it, otherwise only the
    // cell itself) and fills type/items/ghostText. The collection sets source itself. Without these
    // callbacks cells cannot be dragged.
    std::function<bool(int index)> canDragItem;
    std::function<void(DragPayload &payload, const std::vector<int> &indices)> fillDragPayload;
    // Prefetch (optional, in the spirit of UIKit UICollectionViewDataSourcePrefetching): prefetchItems
    // is called for indices that entered the buffer zone around the visible range (to prepare data
    // ahead of time); cancelPrefetching — for those that left it (only pending work is worth
    // canceling).
    std::function<void(const std::vector<int> &indices)> prefetchItems;
    std::function<void(const std::vector<int> &indices)> cancelPrefetching;
};

enum class CollectionSelectionMode {
    None,     // cells are not selected (pure display, e.g. console)
    Single,   // at most one selected
    Multiple, // ⌘/Ctrl-click toggles within the set
};

// Scrollable collection with virtualization and cell reuse: only the visible cells (+ a buffer)
// actually exist, the rest sit in the pool. The layout is defined by CollectionViewLayout
// (list/grid), the data by CollectionViewDataSource. Built on top of ScrollView (vertical scrolling).
// The look of a collection: the selection and hover plates of the cells.
struct CollectionViewAppearance {
    float cellRadius = 0.f; // cell selection — no rounding
    ThemeColor selection = ThemeColor::selection; // when the collection is focused
    ThemeColor selectionInactive = ThemeColor::selectionInactive;
    ThemeColor hover = ThemeColor::rowHover;
    LayerImage selectionImage;
    ThemeColor dropBorder = ThemeColor::accent; // "drop into this item" (setDropHighlightItem)
    float dropBorderWidth = 1.5f;
};

class CollectionView : public ScrollView {
public:
    using SelectionChangedCallback = std::function<void(CollectionView &)>;
    // index<0 — the backdrop; the position is of the window: where to show the menu.
    using ContextMenuCallback = std::function<void(CollectionView &, int index, Point windowPosition)>;
    using ItemActivatedCallback = std::function<void(CollectionView &, int index)>;

    explicit CollectionView(std::shared_ptr<CollectionViewLayout> collectionViewLayout);
    ~CollectionView() override;

    // The look of the collections created from now on (Appearance.hpp).
    static CollectionViewAppearance &defaultAppearance();
    void setAppearance(const CollectionViewAppearance &appearance);
    const CollectionViewAppearance &appearance() const {
        return m_appearance;
    }

    void setDataSource(CollectionViewDataSource dataSource);
    // Where the items are: a list, a grid, a layout of one's own. (The place of the collection
    // itself is layout(), as of any view.)
    void setCollectionViewLayout(std::shared_ptr<CollectionViewLayout> layout);
    const std::shared_ptr<CollectionViewLayout> &collectionViewLayout() const {
        return m_layout;
    }
    void reloadData();     // re-read count, recompute sizes, rebind the visible cells
    void reconfigureItem(int index); // rebind ONE visible cell (the item's data was updated)
    void scrollToBottom(); // scroll to the end (e.g. console after adding rows)

    int numberOfItems() const {
        return m_itemCount;
    }

    void setSelectionMode(CollectionSelectionMode mode);
    CollectionSelectionMode selectionMode() const {
        return m_selectionMode;
    }
    const std::vector<int> &selectedIndices() const {
        return m_selection;
    }
    void setSelectedIndices(std::vector<int> indices);
    bool isSelected(int index) const;
    void clearSelection(); // clear the selection (e.g. when the data set changes)
    void setOnSelectionChanged(SelectionChangedCallback callback);
    // The menu was asked for (View::contextMenu: the secondary button, a held finger) on a cell
    // (index) or on the background (index<0).
    void setOnContextMenu(ContextMenuCallback callback);
    void setOnItemActivated(ItemActivatedCallback callback); // double-click on a cell
    // Scrolls as little as it takes for the item to be in sight, on its way when `animated`.
    void scrollToItem(int index, bool animated = false);
    // "Here it is": scrolls the item into view and blinks its cell for a moment. The selection is
    // not touched. May follow reloadData in the same frame — applied in the next update.
    void flashItem(int index);
    // The item at a point of the content, in sight or not (the indexPathForItem(at:) of a
    // UICollectionView); -1 — none is there. A point of the window has to be over the collection
    // first (pointInside).
    int indexForItemAt(Point point) const;
    // The frame of the cell of an item in the content, in sight or not; a zero one — there is no
    // such item. In the window, for a popover that opens at the cell: convertRectToView.
    Rect frameForItem(int index) const;
    // The item a drag would drop into wears the drop border; -1 — none. The drop itself is the
    // application's (a target above the collection decides by indexForItemAt).
    void setDropHighlightItem(int index);
    int dropHighlightItem() const {
        return m_dropHighlight;
    }

    void update(double deltaTime) override;
    bool keyDown(KeyEvent &event) override; // ↑/↓ — change the selection (when the collection is focused)

    // The value is the number of items, in sight or not.
    void describeAccessibility(Accessibility &accessibility) const override;
    bool revealAccessibilityElement(const std::string &name) override;

protected:
    // On an empty area of the grid: the menu of the background (index<0).
    bool contextMenu(PointerEvent &event) override;
    void focusChanged(bool focused) override; // active/inactive selection color
    void themeChanged() override;             // clears the reuse pool (old theme colors)

private:
    class Cell;
    friend class Cell;

    void updateVisibleCells(bool forceRebuild);
    std::shared_ptr<Cell> acquireCell();
    void recycle(const std::shared_ptr<Cell> &cell);
    void handleCellClicked(int index, bool additive);
    void handleCellClicked(int index, bool additive, bool range);
    void handleCellActivated(int index); // double-click → m_onActivate
    bool beginCellDrag(int index, DragPayload &payload); // drag source: build the payload (multi-selection-aware)
    // Selects the item (if index>=0) and calls the callback; false — the collection has no menu.
    bool handleContextMenu(int index, Point windowPosition);
    void applySelectionToVisible();
    void selectRange(int anchor, int target);
    void moveSelection(NavDirection direction, bool extend); // arrow-key navigation (the layout decides where to)
    bool viewportChanged() const;
    void updatePrefetch(int firstVisible, int lastVisible); // buffer zone diff → prefetch/cancel

    CollectionViewAppearance m_appearance;
    std::shared_ptr<CollectionViewLayout> m_layout;
    CollectionViewDataSource m_dataSource;
    int m_itemCount = 0;

    std::unordered_map<int, std::shared_ptr<Cell>> m_visibleCells; // index → visible cell
    int m_dropHighlight = -1;                                      // the item with the drop border
    std::vector<std::shared_ptr<Cell>> m_recyclePool;              // free cells available for reuse

    CollectionSelectionMode m_selectionMode = CollectionSelectionMode::None;
    std::vector<int> m_selection;
    int m_anchorIndex = -1;
    int m_cursorIndex = -1;
    SelectionChangedCallback m_onSelectionChanged;
    ItemActivatedCallback m_onItemActivated;
    ContextMenuCallback m_onContextMenu;

    int m_pendingFlash = -1;          // flashItem: waits for the reload
    int m_flashIndex = -1;            // the cell that blinks
    double m_flashElapsed = 0.0;
    bool m_flashOn = false;           // the blink is in its lit phase
    bool showsSelected(int index) const; // selected, or lit by the blink
    bool m_needsReload = true;        // full rebuild is deferred to update() (the viewport size is valid there)
    float m_lastOffsetY = -1.f;       // to detect scrolling between frames
    Size m_lastViewport = Size(-1.f, -1.f); // to detect a resize (the grid will be laid out again)
    std::vector<int> m_prefetchedIndices;   // current prefetch buffer zone (sorted)
};

} // namespace PandaUI
