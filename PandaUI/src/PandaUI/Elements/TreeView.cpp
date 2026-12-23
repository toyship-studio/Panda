#include "PandaUI/Elements/TreeView.hpp"
#include "PandaUI/Elements/Flash.hpp"

#include "PandaUI/Core/Animated.hpp"
#include "PandaUI/Core/KeyboardEvent.hpp"
#include "PandaUI/Core/Theme.hpp"
#include "PandaUI/Elements/Control.hpp"
#include "PandaUI/Elements/Disclosure.hpp"
#include "PandaUI/Rendering/UIRenderer.hpp"
#include "PandaUI/Runtime/Context.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

namespace PandaUI {

namespace {
    constexpr double SPRING_OPEN_DELAY = 0.6; // seconds of hovering over a collapsed item before auto-expansion

    constexpr float DRAG_AUTOSCROLL_EDGE = 24.f;   // height of the edge zone (px) where a drag triggers auto-scroll
    constexpr float DRAG_AUTOSCROLL_SPEED = 520.f; // max auto-scroll speed (px/s), right at the edge

    constexpr float OVERSCAN = 220.f; // row realization buffer beyond the visible area (px)
} // namespace

// Tree row: a Control wrapper with a depth indent, a chevron arrow (drawn in draw()) and
// user content. It is reused while scrolling (recycling) — configure() sets everything.
class TreeView::TreeRow : public Control {
public:
    TreeRow(TreeView *tree, std::shared_ptr<View> content)
        : m_tree(tree)
        , m_content(std::move(content)) {
        setCursor(Cursor::PointingHand);
        setFocusable(false); // keys are handled by the tree itself, not by the row
        // A row comes and goes at once — while it scrolls in and out, whatever is animated around
        // it. The tree gives it a transition where it opens and closes rows (rebuildRowsAnimated).
        setTransition(Transition::none());
        layout().setPositionType(PositionType::Absolute);
        layout().setPosition(Edge::Left, Length::points(0.f));
        layout().setWidth(Length::percent(100.f));
        layout().setHeight(Length::points(m_tree->m_rowHeight));
        surface().setCornerRadius(m_tree->appearance().rowRadius);

        // The content does not intercept the pointer — the whole row catches hover/click (otherwise the
        // highlight would appear only over the indent/padding). The content's left edge is set in configure().
        m_content->setUserInteractionEnabled(false);
        m_content->layout().setPositionType(PositionType::Absolute);
        m_content->layout().setPosition(Edge::Top, Length::points(0.f));
        m_content->layout().setPosition(Edge::Bottom, Length::points(0.f));
        m_content->layout().setPosition(Edge::Right, Length::points(m_tree->appearance().rowPaddingRight));
        addSubview(m_content);
    }

    View &content() {
        return *m_content;
    }
    TreeItem item() const {
        return m_item;
    }

    void configure(TreeItem item, int depth, bool expandable, bool expanded, bool selected, bool active, bool dropHighlight) {
        m_item = item;
        m_depth = depth;
        m_expandable = expandable;
        m_expanded = expanded;
        // A row that stays while its item opens or closes inside an animate() turns its arrow
        // with the rows that come and go; one taken from the pool is bound before it is shown.
        m_open = expanded ? 1.f : 0.f;
        m_selected = selected;
        m_active = active;
        m_dropHighlight = dropHighlight;
        const TreeViewAppearance &a = m_tree->appearance();
        layout().setHeight(Length::points(m_tree->m_rowHeight)); // a row of the pool may be of another height
        m_content->layout().setPosition(
            Edge::Left, Length::points(a.basePadLeft + static_cast<float>(depth) * a.indent + a.disclosureSize + a.labelGap)
        );
        m_content->layout().setPosition(Edge::Right, Length::points(a.rowPaddingRight));
        surface().setCornerRadius(a.rowRadius);
        applyStyle();
        setNeedsDisplay();
    }
    void setTop(float y) {
        layout().setPosition(Edge::Top, Length::points(y));
    }
    void setRowSelected(bool selected, bool active) {
        if (m_selected == selected && m_active == active) { return; }
        m_selected = selected;
        m_active = active; // active = the tree is focused → brighter selection
        applyStyle();
    }
    void setDropHighlight(bool highlight) {
        if (m_dropHighlight == highlight) { return; }
        m_dropHighlight = highlight;
        applyStyle();
    }

    void describeAccessibility(Accessibility &accessibility) const override {
        accessibility.role = "row";
        if (m_item != nullptr && m_tree->m_dataSource.titleForItem) {
            accessibility.label = m_tree->m_dataSource.titleForItem(m_item);
        }
        if (m_expandable) { accessibility.value = m_expanded ? "expanded" : "collapsed"; }
        accessibility.selected = m_selected;
    }

protected:
    bool contextMenu(PointerEvent &event) override {
        // The menu of the row: no click on it. A menu is a layer of the window.
        return m_tree->handleContextMenu(m_item, convertToWindow(event.position));
    }
    bool pointerDown(PointerEvent &event) override {
        if (!event.isPrimaryButton()) { return false; } // the other buttons of a mouse do nothing to a row
        if (m_expandable) {
            const Rect worldFrame = getWorldFrame();
            const float localX = event.position.x - worldFrame.origin.x;
            const TreeViewAppearance &a = m_tree->appearance();
            const float left = a.basePadLeft + static_cast<float>(m_depth) * a.indent;
            if (localX >= left && localX <= left + a.disclosureSize + 2.f) {
                m_tree->handleDisclosureClicked(m_item, event.isAltDown);
                return true; // click on the arrow — the row is not selected
            }
        }
        m_additiveClick = event.isSuperDown || event.isControlDown;
        m_rangeClick = event.isShiftDown;
        m_doubleClick = event.clickCount >= 2;
        return Control::pointerDown(event);
    }
    bool prepareDrag(DragPayload &payload, Point) override {
        payload.source = m_tree; // source = this tree; reparent only within it
        payload.ghostText = m_tree->beginItemDrag(m_item); // sets m_dragItems
        if (const auto &fill = m_tree->m_dataSource.fillDragPayload) {
            if (fill(payload, m_tree->m_dragItems)) { return true; }
            m_tree->m_dragItems.clear();
            return false;
        }
        payload.type = m_tree->m_dragType;
        payload.items = m_tree->dragItemIds(); // node ids → external drop targets (e.g. Inspector)
        return true;
    }
    void performPrimaryAction() override {
        // Copies: the callbacks may rebuild the tree, and this row with it.
        TreeView *tree = m_tree;
        const TreeItem item = m_item;
        const bool activate = m_doubleClick && !m_additiveClick && !m_rangeClick;
        m_doubleClick = false;
        tree->handleRowClicked(item, m_additiveClick, m_rangeClick);
        if (activate && tree->m_onItemActivated) { tree->m_onItemActivated(*tree, item); }
    }
    void controlStateChanged(ControlState, ControlState) override {
        applyStyle();
    }
    void themeChanged() override {
        applyStyle();
        setNeedsDisplay();
    }
    void draw(Rect frame) override {
        if (!m_expandable) { return; }
        Context *context = getContext();
        if (!context) { return; }
        UIRenderer &renderer = context->getRenderer();

        const TreeViewAppearance &a = m_tree->appearance();
        const float cx =
            frame.origin.x + a.basePadLeft + static_cast<float>(m_depth) * a.indent + a.disclosureSize * 0.5f;
        const float cy = frame.origin.y + frame.size.height * 0.5f;
        // Soft selection — the chevron is not inverted.
        drawDisclosure(
            renderer,
            Point(cx, cy),
            m_open.presented(),
            a.chevronLong,
            a.chevronShort,
            a.chevronThickness,
            a.chevron.resolve()
        );
    }

private:
    void applyStyle() {
        const TreeViewAppearance &a = m_tree->appearance();
        if (m_selected) {
            setBackgroundColor(m_active ? a.selection : a.selectionInactive); // soft; brighter in focus
        } else if (hasControlState(ControlState::Hovered) || hasControlState(ControlState::Highlighted)) {
            setBackgroundColor(a.hover);
        } else {
            setBackgroundColor(Color(0x00000000));
        }
        if (m_selected && a.selectionImage) {
            surface().setBackgroundImage(a.selectionImage);
        } else {
            surface().clearBackgroundImage();
        }
        // "Drop into this node" target: an accent border on top of the background.
        surface().setBorderWidth(m_dropHighlight ? a.dropBorderWidth : 0.f);
        if (m_dropHighlight) { surface().setBorderColor(a.dropBorder); }
    }

    TreeView *m_tree;
    std::shared_ptr<View> m_content;
    TreeItem m_item = nullptr;
    int m_depth = 0;
    bool m_expandable = false;
    bool m_expanded = false;
    Animated<float> m_open{*this, 0.f}; // how far the arrow is turned to "open"
    bool m_selected = false;
    bool m_active = false; // the tree is focused (for the active selection color)
    bool m_dropHighlight = false;
    bool m_additiveClick = false;
    bool m_rangeClick = false;
    bool m_doubleClick = false; // the press that started this click was the second of a double click
};

/* ------------------------------ TreeView ------------------------------ */

TreeView::TreeView()
    : m_appearance(defaultAppearance()) {
    setScrollDirection(ScrollDirection::Vertical);
    setFocusable(true);             // the tree accepts focus → arrows/Shift work (rows are not focusable)
    setContentSize(Size(0.f, 0.f)); // the content size is computed here from the flat list (virtualization)
}

TreeView::~TreeView() = default;

void TreeView::setDataSource(TreeDataSource dataSource) {
    m_dataSource = std::move(dataSource);
    reloadData();
}

void TreeView::reloadData() {
    requestRebuild();
}

void TreeView::requestRebuild() {
    m_needsRebuild = true;
    setNeedsDisplay();
    // Asked inside an animate(), the rows are rebuilt as a part of it — by its animation, and
    // what it calls when it is over waits for them. Not here: this may be the click of a row the
    // rebuild takes away. At the start of the next update, whatever becomes of the tree by then:
    // the animate() is not kept waiting.
    const Transaction transaction = Transaction::current();
    Context *context = getContext();
    if (m_rebuildPosted || !transaction.isAnimated() || context == nullptr) { return; }
    m_rebuildPosted = true;
    context->postDeferred([weak = weak_from_this(), transaction] {
        const std::shared_ptr<View> self = weak.lock();
        if (!self) { return; }
        TreeView &tree = static_cast<TreeView &>(*self);
        tree.m_rebuildPosted = false;
        if (!tree.m_needsRebuild) { return; }
        // A tree that is not shown rebuilds when it is, at once.
        for (const View *view = &tree; view != nullptr; view = view->getSuperview()) {
            if (!view->isShown()) { return; }
        }
        tree.m_needsRebuild = false;
        transaction.perform([&tree] { tree.rebuildRowsAnimated(); });
    });
}

void TreeView::setRowHeight(float height) {
    if (height <= 0.f || height == m_rowHeight) { return; }
    // The row at the top stays at the top: the rows grow or shrink under the eye, the place in
    // the tree does not jump.
    const Point offset = getContentOffset();
    const float scale = height / m_rowHeight;
    m_rowHeight = height;
    setContentSize(Size(getFrame().size.width, static_cast<float>(m_flat.size()) * m_rowHeight));
    setContentOffset(Point(offset.x, offset.y * scale));
    // The structure did not change: the rows on screen are bound again at the new height (a
    // pinch changes it every frame; the model is not walked for that).
    if (!m_needsRebuild) { updateVisibleRows(true); }
    setNeedsDisplay();
}

void TreeView::reconfigureItem(TreeItem item) {
    if (!m_dataSource.configureCell) { return; }
    for (auto &[index, row] : m_visibleRows) {
        if (row->item() != item) { continue; }
        m_dataSource.configureCell(row->content(), item, m_flat[static_cast<size_t>(index)].depth);
        return;
    }
}

void TreeView::setExpanded(TreeItem item, bool expanded) {
    if (!item) { return; }
    const bool current = m_expanded.count(item) > 0;
    if (current == expanded) { return; }
    if (expanded) {
        m_expanded.insert(item);
    } else {
        m_expanded.erase(item);
    }
    requestRebuild();
}

bool TreeView::isExpanded(TreeItem item) const {
    return m_expanded.count(item) > 0;
}

std::vector<TreeItem> TreeView::expandedItems() const {
    return std::vector<TreeItem>(m_expanded.begin(), m_expanded.end());
}

void TreeView::setExpandedItems(const std::vector<TreeItem> &items) {
    std::unordered_set<TreeItem> expanded;
    for (TreeItem item : items) {
        if (item) { expanded.insert(item); }
    }
    if (expanded == m_expanded) { return; }
    m_expanded = std::move(expanded);
    requestRebuild();
}

void TreeView::setSelectionMode(TreeSelectionMode mode) {
    if (m_selectionMode == mode) { return; }
    m_selectionMode = mode;
    if (mode == TreeSelectionMode::None) {
        m_selection.clear();
    } else if (mode == TreeSelectionMode::Single && m_selection.size() > 1) {
        m_selection.resize(1);
    }
    applySelectionToVisible();
}

bool TreeView::isSelected(TreeItem item) const {
    return std::find(m_selection.begin(), m_selection.end(), item) != m_selection.end();
}

void TreeView::setSelectedItem(TreeItem item) {
    m_selection.clear();
    if (item) { m_selection.push_back(item); }
    m_anchorItem = item;
    m_cursorItem = item;
    applySelectionToVisible();
}

void TreeView::setSelectedItems(const std::vector<TreeItem> &items) {
    m_selection = items;
    m_anchorItem = items.empty() ? nullptr : items.back();
    m_cursorItem = m_anchorItem;
    applySelectionToVisible();
}

void TreeView::revealItem(TreeItem item) {
    m_pendingReveal = item;
    setNeedsDisplay();
}

void TreeView::describeAccessibility(Accessibility &accessibility) const {
    accessibility.role = "tree";
    accessibility.value = std::to_string(m_flat.size());
}

bool TreeView::revealAccessibilityElement(const std::string &name) {
    if (!m_dataSource.titleForItem) { return false; }
    for (size_t index = 0; index < m_flat.size(); ++index) {
        if (m_visibleRows.count(static_cast<int>(index)) != 0) { continue; } // it exists already
        if (m_dataSource.titleForItem(m_flat[index].item) != name) { continue; }
        revealItem(m_flat[index].item);
        return true;
    }
    return false;
}

void TreeView::flashItem(TreeItem item) {
    revealItem(item);
    m_flashItem = item;
    m_flashElapsed = 0.0;
}

bool TreeView::showsSelected(TreeItem item) const {
    return isSelected(item) || (m_flashOn && item == m_flashItem);
}

void TreeView::setOnSelectionChanged(SelectionChangedCallback callback) {
    m_onSelectionChanged = std::move(callback);
}
void TreeView::setOnItemActivated(std::function<void(TreeView &, TreeItem)> callback) {
    m_onItemActivated = std::move(callback);
}

void TreeView::setOnContextMenu(ContextMenuCallback callback) {
    m_onContextMenu = std::move(callback);
}
void TreeView::setCanMove(CanMoveCallback callback) {
    m_canMove = std::move(callback);
}
void TreeView::setOnMove(MoveCallback callback) {
    m_onMove = std::move(callback);
}
void TreeView::setDragType(std::string type) {
    m_dragType = std::move(type);
}

/* ------------------------------ Flatten + virtualization ------------------------------ */

void TreeView::rebuildFlat() {
    m_flat.clear();
    if (!m_dataSource.rootItem || !m_dataSource.numberOfChildren || !m_dataSource.childAt) { return; }
    if (TreeItem root = m_dataSource.rootItem()) { flatten(root, 0); }
}

void TreeView::flatten(TreeItem item, int depth) {
    const int childCount = m_dataSource.numberOfChildren(item);
    m_flat.push_back({item, depth, childCount > 0});
    if (childCount > 0 && isExpanded(item)) {
        for (int i = 0; i < childCount; ++i) { flatten(m_dataSource.childAt(item, i), depth + 1); }
    }
}

bool TreeView::viewportChanged() const {
    const Size viewport = getFrame().size;
    return viewport.width != m_lastViewport.width || viewport.height != m_lastViewport.height;
}

void TreeView::update(double deltaTime) {
    ScrollView::update(deltaTime);

    // Spring-loading: the cursor stays over a collapsed item during a drag → expand it.
    if (m_springItem) {
        m_springElapsed += deltaTime;
        if (m_springElapsed >= SPRING_OPEN_DELAY) {
            TreeItem item = m_springItem;
            m_springItem = nullptr;
            m_springElapsed = 0.0;
            animate(m_appearance.animation, [this, item] { setExpanded(item, true); });
        }
    }

    // Structural rebuild (reload / expansion): rebuild the flat list and rebind the rows.
    // One asked for inside an animate() was made before this, as a part of it (requestRebuild).
    if (m_needsRebuild) {
        m_needsRebuild = false;
        rebuildFlat();
        updateVisibleRows(true);
    }

    // A reveal waits for the rows to be rebuilt and for the tree to have a height (the first frame
    // of a panel has none yet). An item that is not in the tree (its ancestors stayed collapsed, or
    // it left the model) is forgotten.
    if (m_pendingReveal && getFrame().size.height > 0.f) {
        const int idx = flatIndexOf(m_pendingReveal);
        m_pendingReveal = nullptr;
        if (idx >= 0) { scrollItemIntoView(idx); }
    }

    // The blink of flashItem: three short flashes, then the row is as it was.
    if (m_flashItem) {
        m_flashElapsed += deltaTime;
        const bool done = m_flashElapsed >= Flash::DURATION;
        const bool on = !done && Flash::isLit(m_flashElapsed);
        if (done) { m_flashItem = nullptr; }
        if (on != m_flashOn) {
            m_flashOn = on;
            applySelectionToVisible();
            setNeedsDisplay();
        }
    }

    // Auto-scroll near the edges during a drag: ticked every frame (the cursor may sit still at the border).
    if (m_dragInside) {
        const Rect view = getWorldFrame();
        const float top = view.origin.y;
        const float bottom = view.origin.y + view.size.height;
        float speed = 0.f;
        if (m_lastDragCursor.y < top + DRAG_AUTOSCROLL_EDGE) {
            const float t = (top + DRAG_AUTOSCROLL_EDGE - m_lastDragCursor.y) / DRAG_AUTOSCROLL_EDGE;
            speed = -DRAG_AUTOSCROLL_SPEED * std::clamp(t, 0.f, 1.f);
        } else if (m_lastDragCursor.y > bottom - DRAG_AUTOSCROLL_EDGE) {
            const float t = (m_lastDragCursor.y - (bottom - DRAG_AUTOSCROLL_EDGE)) / DRAG_AUTOSCROLL_EDGE;
            speed = DRAG_AUTOSCROLL_SPEED * std::clamp(t, 0.f, 1.f);
        }
        if (speed != 0.f) {
            const Point before = getContentOffset();
            setContentOffset(Point(before.x, before.y + speed * static_cast<float>(deltaTime)));
            if (getContentOffset().y != before.y) {
                updateVisibleRows(false);              // show the rows that have scrolled in
                updateDropForCursor(m_lastDragCursor); // rows moved under the still cursor — recompute the target
            }
        }
    }

    // Realize the visible rows for the current scroll/viewport (regular scrolling, resize, first layout).
    if (viewportChanged() || getContentOffset().y != m_lastOffsetY) { updateVisibleRows(viewportChanged()); }
}

void TreeView::updateVisibleRows(bool forceRebind) {
    const Size viewport = getFrame().size;
    if (viewport.height <= 0.f) {
        // Not laid out (the first frame of a panel, a tree that was hidden): the rows are bound
        // when the tree gets its size. The size is remembered as none, so that getting the same
        // size back counts as a change — otherwise a tree hidden and shown again would keep the
        // rows of what it showed before.
        m_lastViewport = viewport;
        return;
    }

    if (forceRebind) {
        setContentSize(Size(viewport.width, static_cast<float>(m_flat.size()) * m_rowHeight));
        for (auto &entry : m_visibleRows) { recycle(entry.second); }
        m_visibleRows.clear();
    }
    m_lastViewport = viewport;
    m_lastOffsetY = getContentOffset().y;

    if (m_flat.empty() || !m_dataSource.configureCell) { return; }

    const float visibleTop = m_lastOffsetY - OVERSCAN;
    const float visibleBottom = m_lastOffsetY + viewport.height + OVERSCAN;
    int first = std::max(0, static_cast<int>(std::floor(visibleTop / m_rowHeight)));
    int last = std::min(static_cast<int>(m_flat.size()) - 1, static_cast<int>(std::floor(visibleBottom / m_rowHeight)));

    // Recycle the rows outside the range.
    for (auto it = m_visibleRows.begin(); it != m_visibleRows.end();) {
        if (it->first < first || it->first > last) {
            recycle(it->second);
            it = m_visibleRows.erase(it);
        } else {
            ++it;
        }
    }
    // Realize the missing ones within the range.
    for (int i = first; i <= last; ++i) {
        if (m_visibleRows.find(i) != m_visibleRows.end()) { continue; }
        std::shared_ptr<TreeRow> row = acquireRow();
        bindRow(*row, i);
        addContentSubview(row);
        m_visibleRows[i] = row;
    }
}

void TreeView::bindRow(TreeRow &row, int flatIndex) {
    const FlatItem &fi = m_flat[static_cast<size_t>(flatIndex)];
    row.configure(
        fi.item,
        fi.depth,
        fi.expandable,
        isExpanded(fi.item),
        showsSelected(fi.item),
        isFocused() || (m_flashOn && fi.item == m_flashItem),
        flatIndex == m_dropHighlightIndex
    );
    m_dataSource.configureCell(row.content(), fi.item, fi.depth);
    row.setTop(static_cast<float>(flatIndex) * m_rowHeight);
}

void TreeView::rebuildRowsAnimated() {
    // Where every item was in the list, and where it is in the list made now.
    std::unordered_map<TreeItem, int> indexBefore;
    indexBefore.reserve(m_flat.size());
    for (size_t i = 0; i < m_flat.size(); ++i) { indexBefore.emplace(m_flat[i].item, static_cast<int>(i)); }
    const std::vector<FlatItem> flatBefore = std::move(m_flat);
    rebuildFlat();

    const Size viewport = getFrame().size;
    if (viewport.height <= 0.f || !m_dataSource.configureCell) {
        updateVisibleRows(true); // not laid out, nothing to show: as without an animation
        return;
    }
    std::unordered_map<TreeItem, int> indexNow;
    indexNow.reserve(m_flat.size());
    for (size_t i = 0; i < m_flat.size(); ++i) { indexNow.emplace(m_flat[i].item, static_cast<int>(i)); }
    const auto isGone = [&](int index) {
        return indexNow.find(flatBefore[static_cast<size_t>(index)].item) == indexNow.end();
    };
    const auto isNew = [&](int index) {
        return indexBefore.find(m_flat[static_cast<size_t>(index)].item) == indexBefore.end();
    };

    const float height = m_rowHeight;
    const auto topOf = [height](int index) { return static_cast<float>(index) * height; };
    setContentSize(Size(viewport.width, topOf(static_cast<int>(m_flat.size()))));
    m_lastViewport = viewport;
    m_lastOffsetY = getContentOffset().y;
    const int countBefore = static_cast<int>(flatBefore.size());
    const int count = static_cast<int>(m_flat.size());
    const int first = std::max(0, static_cast<int>(std::floor((m_lastOffsetY - OVERSCAN) / height)));
    const int last =
        std::min(count - 1, static_cast<int>(std::floor((m_lastOffsetY + viewport.height + OVERSCAN) / height)));

    // The rows that exist, the top one first: the run of rows that go together is found once.
    std::vector<std::pair<int, std::shared_ptr<TreeRow>>> rowsBefore(m_visibleRows.begin(), m_visibleRows.end());
    std::sort(rowsBefore.begin(), rowsBefore.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    m_visibleRows.clear();

    std::unordered_map<int, std::shared_ptr<TreeRow>> rows;
    int goneFrom = 0;
    int goneTo = -1;
    Transition goneTransition;
    for (const auto &[indexWas, row] : rowsBefore) {
        const auto now = indexNow.find(row->item());
        if (now != indexNow.end() && now->second >= first && now->second <= last) {
            // Its item stays in sight: the row goes to its new place with the layout.
            bindRow(*row, now->second);
            rows[now->second] = row;
            continue;
        }
        if (now != indexNow.end()) {
            // Its item stays in the tree, out of the rows that exist: the row leaves for its place.
            row->setTransition(Transition::move(Point(0.f, topOf(now->second) - topOf(indexWas))));
        } else {
            // Its item is gone with a run of rows — the ones a row above has closed over. They are
            // covered together, from below, as the rows after them come up; a run goes with the
            // row before it when that one moves.
            if (indexWas < goneFrom || indexWas > goneTo) {
                goneFrom = indexWas;
                goneTo = indexWas;
                while (goneFrom > 0 && isGone(goneFrom - 1)) { --goneFrom; }
                while (goneTo + 1 < countBefore && isGone(goneTo + 1)) { ++goneTo; }
                const int above = goneFrom > 0 ? indexNow.at(flatBefore[static_cast<size_t>(goneFrom - 1)].item) : -1;
                goneTransition = Transition::reveal(
                    Rect(0.f, topOf(goneFrom), viewport.width, topOf(goneTo + 1) - topOf(goneFrom)),
                    Rect(0.f, topOf(above + 1), viewport.width, 0.f),
                    Point(0.f, topOf(above + 1) - topOf(goneFrom))
                );
            }
            row->setTransition(goneTransition);
        }
        recycle(row);
        row->setTransition(Transition::none());
    }

    int newFrom = 0;
    int newTo = -1;
    Transition newTransition;
    for (int index = first; index <= last; ++index) {
        if (const auto kept = rows.find(index); kept != rows.end()) {
            // The rows stand in the order of the list, as a rebuild without an animation leaves
            // them: what reads the tree reads the same either way.
            addContentSubview(kept->second);
            continue;
        }
        std::shared_ptr<TreeRow> row = acquireRow();
        bindRow(*row, index);
        const auto was = indexBefore.find(m_flat[static_cast<size_t>(index)].item);
        if (was != indexBefore.end()) {
            // Its item was in the tree, out of the rows that existed: the row comes from its place.
            row->setTransition(Transition::move(Point(0.f, topOf(was->second) - topOf(index))));
        } else {
            // Its item came with a run of rows — the ones a row above has opened: uncovered
            // together, from the top, as the rows after them go down.
            if (index < newFrom || index > newTo) {
                newFrom = index;
                newTo = index;
                while (newFrom > 0 && isNew(newFrom - 1)) { --newFrom; }
                while (newTo + 1 < count && isNew(newTo + 1)) { ++newTo; }
                const int above = newFrom > 0 ? indexBefore.at(m_flat[static_cast<size_t>(newFrom - 1)].item) : -1;
                newTransition = Transition::reveal(
                    Rect(0.f, topOf(above + 1), viewport.width, 0.f),
                    Rect(0.f, topOf(newFrom), viewport.width, topOf(newTo + 1) - topOf(newFrom)),
                    Point(0.f, topOf(above + 1) - topOf(newFrom))
                );
            }
            row->setTransition(newTransition);
        }
        addContentSubview(row);
        row->setTransition(Transition::none());
        rows[index] = row;
    }
    m_visibleRows = std::move(rows);
}

std::shared_ptr<TreeView::TreeRow> TreeView::acquireRow() {
    if (!m_recyclePool.empty()) {
        std::shared_ptr<TreeRow> row = m_recyclePool.back();
        m_recyclePool.pop_back();
        return row;
    }
    std::shared_ptr<View> content = m_dataSource.cellForReuse ? m_dataSource.cellForReuse() : std::make_shared<View>();
    return std::make_shared<TreeRow>(this, std::move(content));
}

void TreeView::recycle(const std::shared_ptr<TreeRow> &row) {
    getContentView()->removeSubview(row);
    m_recyclePool.push_back(row);
}

int TreeView::flatIndexOf(TreeItem item) const {
    for (int i = 0; i < static_cast<int>(m_flat.size()); ++i) {
        if (m_flat[i].item == item) { return i; }
    }
    return -1;
}

int TreeView::subtreeEndIndex(int flatIndex) const {
    if (flatIndex < 0 || flatIndex >= static_cast<int>(m_flat.size())) { return flatIndex; }
    const int depth = m_flat[flatIndex].depth;
    int end = flatIndex;
    for (int i = flatIndex + 1; i < static_cast<int>(m_flat.size()) && m_flat[i].depth > depth; ++i) { end = i; }
    return end;
}

/* ------------------------------ Selection / context ------------------------------ */

void TreeView::handleRowClicked(TreeItem item, bool additive, bool range) {
    if (m_selectionMode == TreeSelectionMode::None) { return; }

    if (m_selectionMode == TreeSelectionMode::Multiple && range && m_anchorItem) {
        // Shift — select the range from the anchor to the item; the anchor stays, the cursor moves to the item.
        selectRange(m_anchorItem, item);
        m_cursorItem = item;
    } else if (m_selectionMode == TreeSelectionMode::Multiple && additive) {
        // ⌘/Ctrl — toggle the item in the set; it becomes the anchor/cursor.
        auto it = std::find(m_selection.begin(), m_selection.end(), item);
        if (it != m_selection.end()) {
            m_selection.erase(it);
        } else {
            m_selection.push_back(item);
        }
        m_anchorItem = item;
        m_cursorItem = item;
    } else {
        // Plain click — select exactly one; it is the new anchor/cursor.
        m_selection.assign(1, item);
        m_anchorItem = item;
        m_cursorItem = item;
    }
    applySelectionToVisible();
    if (m_onSelectionChanged) { m_onSelectionChanged(*this); }
}

void TreeView::handleDisclosureClicked(TreeItem item, bool wholeBranch) {
    animate(m_appearance.animation, [this, item, wholeBranch] {
        if (wholeBranch) {
            setBranchExpanded(item, !isExpanded(item));
        } else {
            setExpanded(item, !isExpanded(item));
        }
    });
}

void TreeView::setBranchExpanded(TreeItem item, bool expanded) {
    if (!item || !m_dataSource.numberOfChildren) { return; }
    std::vector<TreeItem> pending = {item};
    while (!pending.empty()) {
        TreeItem next = pending.back();
        pending.pop_back();
        const int count = m_dataSource.numberOfChildren(next);
        if (count <= 0) { continue; }
        setExpanded(next, expanded);
        for (int index = 0; index < count; index++) { pending.push_back(m_dataSource.childAt(next, index)); }
    }
}

bool TreeView::handleContextMenu(TreeItem item, Point position) {
    if (!m_onContextMenu) { return false; } // a tree with no menu: the press is a press
    // The menu of an unselected item makes it the selection (as in file managers).
    if (item && m_selectionMode != TreeSelectionMode::None && !isSelected(item)) {
        m_selection.assign(1, item);
        m_anchorItem = item;
        m_cursorItem = item;
        applySelectionToVisible();
        if (m_onSelectionChanged) { m_onSelectionChanged(*this); }
    }
    m_onContextMenu(*this, item, position);
    return true;
}

void TreeView::applySelectionToVisible() {
    for (auto &entry : m_visibleRows) {
        TreeItem item = entry.second->item();
        // A blinking row is lit in the active color, whichever view has the focus.
        entry.second->setRowSelected(showsSelected(item), isFocused() || (m_flashOn && item == m_flashItem));
    }
}

void TreeView::focusChanged(bool) {
    applySelectionToVisible(); // active/inactive selection color
}

void TreeView::themeChanged() {
    // Visible rows are re-themed by the theme propagating through the tree; pooled rows are not.
    // The pool is cleared so that reused rows do not keep the colors of the previous theme.
    m_recyclePool.clear();
}

TreeViewAppearance &TreeView::defaultAppearance() {
    static TreeViewAppearance appearance;
    return appearance;
}

void TreeView::setAppearance(const TreeViewAppearance &appearance) {
    m_appearance = appearance;
    // The rows take their geometry and colors when they are bound (configure): rebind everything.
    m_recyclePool.clear();
    m_needsRebuild = true;
    setNeedsLayout();
}

bool TreeView::contextMenu(PointerEvent &event) {
    // Asked here when no row answered, on an empty area: the menu with an empty item (e.g. "create
    // in the root").
    return handleContextMenu(nullptr, convertToWindow(event.position));
}

bool TreeView::pointerDown(PointerEvent &event) {
    // A click gets here only when it misses the rows (the Control rows consume it), i.e. on an empty
    // area: it clears the selection (as in file managers/NSOutlineView). Then it is passed on to the
    // base ScrollView to preserve drag-to-scroll.
    if (!event.isPrimaryButton()) { return false; }
    if (m_selectionMode != TreeSelectionMode::None && !m_selection.empty()) {
        m_selection.clear();
        m_anchorItem = nullptr;
        m_cursorItem = nullptr;
        applySelectionToVisible();
        if (m_onSelectionChanged) { m_onSelectionChanged(*this); }
    }
    return ScrollView::pointerDown(event);
}

/* ------------------------------ Keyboard navigation ------------------------------ */

TreeItem TreeView::currentItem() const {
    return m_cursorItem ? m_cursorItem : selectedItem();
}

void TreeView::selectSingle(TreeItem item) {
    m_selection.assign(1, item);
    m_anchorItem = item;
    m_cursorItem = item;
    const int idx = flatIndexOf(item);
    if (idx >= 0) { scrollItemIntoView(idx); }
    applySelectionToVisible();
    if (m_onSelectionChanged) { m_onSelectionChanged(*this); }
}

void TreeView::selectRange(TreeItem anchor, TreeItem target) {
    int a = flatIndexOf(anchor);
    int b = flatIndexOf(target);
    if (a < 0 || b < 0) {
        m_selection.assign(1, target);
        return;
    }
    if (a > b) { std::swap(a, b); }
    m_selection.clear();
    for (int i = a; i <= b; ++i) { m_selection.push_back(m_flat[i].item); }
}

void TreeView::moveCursor(int delta, bool extend) {
    if (m_flat.empty()) { return; }
    int idx = flatIndexOf(currentItem());
    if (idx < 0) { idx = delta > 0 ? -1 : static_cast<int>(m_flat.size()); } // first step → 0 or the last one
    const int next = std::clamp(idx + delta, 0, static_cast<int>(m_flat.size()) - 1);
    m_cursorItem = m_flat[next].item;

    if (extend && m_selectionMode == TreeSelectionMode::Multiple) {
        selectRange(m_anchorItem ? m_anchorItem : m_cursorItem, m_cursorItem);
    } else {
        m_selection.assign(1, m_cursorItem);
        m_anchorItem = m_cursorItem;
    }
    scrollItemIntoView(next);
    applySelectionToVisible();
    if (m_onSelectionChanged) { m_onSelectionChanged(*this); }
}

void TreeView::collapseOrMoveToParent() {
    const TreeItem item = currentItem();
    const int idx = flatIndexOf(item);
    if (idx < 0) { return; }
    if (m_flat[idx].expandable && isExpanded(item)) {
        animate(m_appearance.animation, [this, item] { setExpanded(item, false); }); // expanded → collapse
        return;
    }
    // otherwise — go to the parent: the nearest previous row of a smaller depth
    const int depth = m_flat[idx].depth;
    for (int i = idx - 1; i >= 0; --i) {
        if (m_flat[i].depth == depth - 1) {
            selectSingle(m_flat[i].item);
            return;
        }
    }
}

void TreeView::expandOrMoveToChild() {
    const TreeItem item = currentItem();
    const int idx = flatIndexOf(item);
    if (idx < 0) { return; }
    if (m_flat[idx].expandable && !isExpanded(item)) {
        animate(m_appearance.animation, [this, item] { setExpanded(item, true); }); // collapsed → expand
        return;
    }
    // otherwise — go to the first child (the next row of a greater depth)
    if (idx + 1 < static_cast<int>(m_flat.size()) && m_flat[idx + 1].depth == m_flat[idx].depth + 1) {
        selectSingle(m_flat[idx + 1].item);
    }
}

void TreeView::scrollItemIntoView(int flatIndex) {
    const float rowTop = static_cast<float>(flatIndex) * m_rowHeight;
    const float rowBottom = rowTop + m_rowHeight;
    const float viewTop = getContentOffset().y;
    const float viewHeight = getFrame().size.height;
    if (rowTop < viewTop) {
        setContentOffset(Point(0.f, rowTop));
    } else if (rowBottom > viewTop + viewHeight) {
        setContentOffset(Point(0.f, rowBottom - viewHeight));
    }
}

bool TreeView::keyDown(KeyEvent &event) {
    if (m_selectionMode == TreeSelectionMode::None || m_flat.empty()) { return false; }
    switch (event.key) {
        case Key::Up: moveCursor(-1, event.isShiftDown); return true;
        case Key::Down: moveCursor(1, event.isShiftDown); return true;
        // Alt (Option): the whole branch under the row opens or closes, as in the Finder.
        case Key::Left:
            if (event.isAltDown) {
                animate(m_appearance.animation, [this] { setBranchExpanded(currentItem(), false); });
            } else {
                collapseOrMoveToParent();
            }
            return true;
        case Key::Right:
            if (event.isAltDown) {
                animate(m_appearance.animation, [this] { setBranchExpanded(currentItem(), true); });
            } else {
                expandOrMoveToChild();
            }
            return true;
        default: return false;
    }
}

/* ------------------------------ Drag and drop ------------------------------ */

std::string TreeView::beginItemDrag(TreeItem item) {
    if (m_selectionMode != TreeSelectionMode::None && isSelected(item) && m_selection.size() > 1) {
        m_dragItems = m_selection;
    } else {
        m_dragItems = {item};
    }
    if (m_dragItems.size() == 1) {
        return m_dataSource.titleForItem ? m_dataSource.titleForItem(item) : "1 item";
    }
    return std::to_string(m_dragItems.size()) + " items";
}

std::vector<std::uint64_t> TreeView::dragItemIds() const {
    std::vector<std::uint64_t> ids;
    if (!m_dataSource.idForItem) { return ids; }
    ids.reserve(m_dragItems.size());
    for (TreeItem item : m_dragItems) { ids.push_back(m_dataSource.idForItem(item)); }
    return ids;
}

bool TreeView::canAcceptDrop(const DragInfo &drag) {
    return drag.payload.type == m_dragType && drag.payload.source == this && !m_dragItems.empty();
}

TreeItem TreeView::itemAt(Point position) const {
    if (!getWorldFrame().contains(position)) { return nullptr; }
    for (const auto &entry : m_visibleRows) {
        const Rect frame = entry.second->getWorldFrame();
        if (position.y >= frame.origin.y && position.y < frame.origin.y + frame.size.height) {
            return entry.first >= 0 && entry.first < static_cast<int>(m_flat.size()) ? m_flat[static_cast<size_t>(entry.first)].item : nullptr;
        }
    }
    return nullptr;
}

Rect TreeView::frameOfItem(TreeItem item) const {
    const auto it = m_visibleRows.find(flatIndexOf(item));
    if (it == m_visibleRows.end() || !it->second) { return Rect(); }
    return it->second->convertToWindow(it->second->getWorldFrame());
}

TreeView::DropTarget TreeView::computeDropTarget(Point position) const {
    DropTarget target;

    // The row under the cursor → its item = the new parent; the empty zone below → the root.
    int idx = -1;
    for (const auto &entry : m_visibleRows) {
        const Rect wf = entry.second->getWorldFrame();
        if (position.y >= wf.origin.y && position.y < wf.origin.y + wf.size.height) {
            idx = entry.first;
            break;
        }
    }

    if (idx < 0) { // the empty zone below the rows → into the tree root
        target.parent = m_dataSource.rootItem ? m_dataSource.rootItem() : nullptr;
        target.flatIndex = -1;
        target.valid = !m_dragItems.empty() && target.parent != nullptr;
        return target;
    }

    // Dropping onto the dragged item itself or into its subtree is not allowed (otherwise a cycle).
    for (TreeItem dragged : m_dragItems) {
        const int d = flatIndexOf(dragged);
        if (d >= 0 && idx >= d && idx <= subtreeEndIndex(d)) {
            target.valid = false;
            return target;
        }
    }
    target.parent = m_flat[idx].item;
    target.flatIndex = idx;
    target.valid = true;
    return target;
}

void TreeView::setDropHighlightItem(TreeItem item) {
    applyDropHighlight(item ? flatIndexOf(item) : -1);
}

void TreeView::applyDropHighlight(int flatIndex) {
    if (flatIndex == m_dropHighlightIndex) { return; }
    auto previous = m_visibleRows.find(m_dropHighlightIndex);
    if (previous != m_visibleRows.end()) { previous->second->setDropHighlight(false); }
    m_dropHighlightIndex = flatIndex;
    auto current = m_visibleRows.find(m_dropHighlightIndex);
    if (current != m_visibleRows.end()) { current->second->setDropHighlight(true); }
    setNeedsDisplay();
}

void TreeView::updateDropForCursor(Point position) {
    DropTarget target = computeDropTarget(position);
    if (target.valid && m_canMove && !m_canMove(m_dragItems, target.parent)) { target.valid = false; }

    applyDropHighlight(target.valid ? target.flatIndex : -1);

    // Spring-loading: over a collapsed expandable item the auto-expand timer is started.
    TreeItem candidate = nullptr;
    if (target.valid && target.flatIndex >= 0) {
        const FlatItem &fi = m_flat[target.flatIndex];
        if (fi.expandable && !isExpanded(fi.item)) { candidate = fi.item; }
    }
    if (candidate != m_springItem) {
        m_springItem = candidate;
        m_springElapsed = 0.0;
    }
}

void TreeView::dragUpdated(const DragInfo &drag) {
    m_dragInside = true;
    m_lastDragCursor = drag.position;
    updateDropForCursor(drag.position);
}

void TreeView::dragExited() {
    clearDrag();
}

void TreeView::clearDrag() {
    applyDropHighlight(-1);
    m_dragItems.clear();
    m_springItem = nullptr;
    m_springElapsed = 0.0;
    m_dragInside = false;
    setNeedsDisplay();
}

bool TreeView::performDrop(const DragInfo &drag) {
    DropTarget target = computeDropTarget(drag.position);
    if (target.valid && m_canMove && !m_canMove(m_dragItems, target.parent)) { target.valid = false; }

    // Top-level ones only: an item whose ancestor is also being dragged moves along with it.
    std::vector<TreeItem> items;
    for (TreeItem dragged : m_dragItems) {
        const int d = flatIndexOf(dragged);
        bool covered = false;
        for (TreeItem other : m_dragItems) {
            if (other == dragged) { continue; }
            const int o = flatIndexOf(other);
            if (o >= 0 && d > o && d <= subtreeEndIndex(o)) {
                covered = true;
                break;
            }
        }
        if (!covered) { items.push_back(dragged); }
    }
    const TreeItem parent = target.parent;
    const bool ok = target.valid && !items.empty();
    clearDrag();
    if (!ok) { return false; }

    if (m_onMove) { m_onMove(items, parent); } // the application changes the model and calls reloadData()
    if (parent) { setExpanded(parent, true); } // expand the target to make the moved items visible
    return true;
}

} // namespace PandaUI
