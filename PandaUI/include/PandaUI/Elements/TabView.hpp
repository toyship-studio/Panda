#pragma once

#include "PandaUI/Core/Appearance.hpp"

#include "PandaUI/Core/TextureHandle.hpp"
#include "PandaUI/Elements/Panel.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace PandaUI {

class View;
class Label;

// Tabbed container: a row of headers + the content area of the selected tab. Headers are dragged via the
// shared drag-and-drop: reorder within its own bar with a vertical indicator line, and, when a drag group
// is set, transfer between different TabViews (docking). A tab has an "unsaved" indicator (a dot). The
// content of every tab always stays alive and is switched by visibility.
// The look of a tab bar: the bar, the tabs and their text per state, the close cross, the unsaved
// dot, the drop line of a drag.
struct TabViewAppearance {
    float tabHeight = 32.f;
    float tabGap = 0.f;    // the tabs are flush, separated by a thin line (as in Zed)
    float tabRadius = 0.f; // flat tabs
    float tabPaddingLeft = 12.f;
    float iconSize = 14.f;
    float iconGap = 6.f;
    float dotSize = 7.f;     // the "unsaved" indicator
    float closeSlot = 24.f;  // the trailing zone of the close cross or the dot
    float closeGlyph = 8.f;  // the drawn close cross
    float closeThickness = 1.4f;
    float separatorWidth = 1.f;
    float dropLineWidth = 2.f;
    Font font = Font(16.f);
    ThemeColor barBackground = ThemeColor::surfaceVariant;
    ThemeColor tabSelected = ThemeColor::windowBackground; // the active tab merges with the content below
    ThemeColor tabNormal = Color(0.f, 0.f, 0.f, 0.f);      // the strip shows through; no hover plate
    LayerImage tabSelectedImage;
    ThemeColor textSelected = ThemeColor::textPrimary;
    ThemeColor textNormal = ThemeColor::textMuted;
    ThemeColor separator = ThemeColor::border;
    ThemeColor closeGlyphColor = ThemeColor::textMuted;
    ThemeColor dropLine = ThemeColor::accent;
};

// How a tab is dragged.
enum class TabDrag {
    None,      // not at all
    WithinBar, // reordered in its bar; other bars do not take it
    Free,      // reordered, and moved to the other bars of the drag group
};

class TabView : public Panel {
public:
    using SelectionChangedCallback = std::function<void(TabView &)>;
    using ReorderCallback = std::function<void(TabView &, int from, int to)>;
    using TabClosedCallback = std::function<void(TabView &, int index)>;
    // A tab was moved FROM another TabView (of the same group) into this one, to position destIndex; tabId
    // is its id in source. Applying the move (transferring the data/panel) is up to the application.
    using TabMovedCallback = std::function<void(TabView &source, std::uint64_t tabId, int destIndex)>;
    // The menu of a tab was asked for at this position of the window: where to show it.
    using TabContextMenuCallback = std::function<void(TabView &, int index, Point windowPosition)>;
    using TabDoubleClickCallback = std::function<void(TabView &, int index)>; // double-click (pins the preview)
    // Gate for closing via the close button: false — the close is cancelled (unsaved changes, etc.).
    using TabCloseRequestCallback = std::function<bool(TabView &, int index)>;

    TabView();
    ~TabView() override;

    // The look of the tab views created from now on (Appearance.hpp).
    static TabViewAppearance &defaultAppearance();
    void setAppearance(const TabViewAppearance &appearance);
    const TabViewAppearance &appearance() const {
        return m_appearance;
    }

    // closable=true → the tab has a close button. id — a stable identifier (for transfer between
    // bars); 0 → auto id. drag — whether the tab is dragged at all, only to another place of its
    // own bar, or to any bar of the drag group.
    // icon (optional, valid handle) — a tintable icon to the left of the title (docking: the panel icon
    // from the strip).
    int addTab(
        std::string title, std::shared_ptr<View> content, bool closable = true, std::uint64_t id = 0,
        TabDrag drag = TabDrag::Free, TextureHandle icon = {}
    );

    void setSelectedIndex(int index);
    int selectedIndex() const {
        return m_selectedIndex;
    }
    // Gives the keyboard focus to the content of the selected tab: to the view in it that had the
    // focus last, and in a tab that did not have it yet — to the first view that takes it (a text
    // field only when there is nothing else). A click on a tab does the same. Nothing is scrolled.
    void focusSelectedContent();
    // What a tab shows, by its index; an index with no tab is nothing to set.
    void setTitle(std::string title, int tab);
    std::string titleForTab(int tab) const; // empty — there is no such tab
    void setDirty(bool dirty, int tab);     // "unsaved" indicator (a dot next to the title)
    // Preview tab (unpinned, the VS Code/Zed model): the title is in italics (a synthetic slant done
    // by the renderer — the font set has no italic faces). Clearing/setting it is application policy
    // (a double-click usually pins: setOnTabDoubleClicked → setPreview(false, tab)).
    void setPreview(bool preview, int tab);
    bool isPreview(int tab) const;
    void setIcon(TextureHandle icon, int tab); // change/remove (invalid) the tab icon
    // Replaces the tab content IN PLACE (a preview tab shows a different object): the old content is
    // detached from the hierarchy and returned; the tab/selection/order are left untouched.
    std::shared_ptr<View> setContent(std::shared_ptr<View> content, int tab);
    int numberOfTabs() const {
        return static_cast<int>(m_tabs.size());
    }
    std::uint64_t tabId(int index) const; // stable id of tab index (0 if out of range)
    void describeAccessibility(Accessibility &accessibility) const override {
        accessibility.role = "tabs";
    }

    void setOnSelectionChanged(SelectionChangedCallback callback);
    void setOnReorder(ReorderCallback callback);     // (from, to) after a reorder within this bar
    void setOnTabClosed(TabClosedCallback callback); // (index) after a tab is closed via the close button
    void setOnTabMoved(TabMovedCallback callback);   // a tab was moved in from another bar (of the same group)
    // The menu of a tab was asked for (View::contextMenu: the secondary button, a held finger).
    void setOnTabContextMenu(TabContextMenuCallback callback);
    void setOnTabDoubleClicked(TabDoubleClickCallback callback); // double-click on a tab
    void setOnTabCloseRequest(TabCloseRequestCallback callback); // gate BEFORE closing via the close button

    // Right accessory in the tab bar (pinned to the right edge) — e.g. the "+"/maximize buttons. Survives rebuild.
    void setTrailingAccessory(std::shared_ptr<View> accessory);
    const std::shared_ptr<View> &trailingAccessory() const {
        return m_trailingAccessory;
    }
    // What the content area shows while there is no tab (a hint, a way to open something);
    // null — nothing. It fills the area and steps aside as soon as a tab is added.
    void setEmptyView(std::shared_ptr<View> view);
    const std::shared_ptr<View> &emptyView() const {
        return m_emptyView;
    }

    // Removes tab index and returns its content (for docking — transfer to another TabView). onClose is NOT called.
    std::shared_ptr<View> removeTab(int index);
    void removeAllTabs();
    // Hides the tab bar when there is a single tab (a lone dock looks like a panel without a bar — as in the design).
    void setHidesTabBarWhenSingle(bool hide);
    bool hidesTabBarWhenSingle() const {
        return m_hidesTabBarWhenSingle;
    }
    // Docking group: tab transfer is allowed between TabViews with the same NON-empty group. Empty by
    // default — no transfer between bars, only reorder within itself.
    void setTabDragGroup(std::string group);
    const std::string &tabDragGroup() const {
        return m_dragGroup;
    }

    bool canAcceptDrop(const DragInfo &drag) override; // accepts "tabview.tab" from itself or from its group
    void dragUpdated(const DragInfo &drag) override;   // indicator line of the insertion position
    void dragExited() override;
    bool performDrop(const DragInfo &drag) override; // reorder (own bar) or transfer (another bar of the group)

protected:
    void themeChanged() override;
    void layoutSubviews() override; // deferred scroll to the active tab (frames are ready)

private:
    class Tab;
    friend class Tab;

    struct TabItem {
        std::shared_ptr<Tab> control;
        std::shared_ptr<View> content;
        std::uint64_t id = 0;
    };

    Tab *tabAt(int index) const; // null — there is no such tab
    void selectTab(Tab *tab);
    void closeTab(Tab *tab);
    // The menu of a tab → callback with the index; false — the tabs have no menu.
    bool tabContextMenu(Tab *tab, Point windowPosition);
    void tabDoubleClicked(Tab *tab); // double-click → callback with the index
    int indexOfTab(Tab *tab) const;
    int indexOfTabId(std::uint64_t id) const;
    int computeInsertIndex(const DragInfo &drag) const; // the place among the tabs under the cursor (0..numberOfTabs)
    void showDropLine(int insertIndex);                 // show/reposition the vertical line
    void hideDropLine();
    void rebuildTabBar();         // rearrange the headers in the bar in the current m_tabs order
    void applySelection();        // highlight of the selected tab
    void applyContent();          // show the content of the selected tab, hide the rest
    void applyTabBarVisibility(); // hide/show the bar based on m_hidesTabBarWhenSingle and the tab count

    void applyAppearance();

    TabViewAppearance m_appearance;
    std::shared_ptr<Panel> m_tabBar;
    std::shared_ptr<class ScrollView> m_tabsScroll; // the tabs scroll, the accessory is pinned on the right
    bool m_pendingRevealSelected = false;
    std::shared_ptr<Panel> m_contentArea;
    std::shared_ptr<View> m_trailingAccessory; // right accessory of the tab bar; null — none
    std::shared_ptr<View> m_emptyView;          // shown in the content area while there are no tabs; null — none
    std::shared_ptr<Panel> m_dropLine;          // vertical indicator line of the insertion position during a drag
    bool m_hidesTabBarWhenSingle = false;
    std::vector<TabItem> m_tabs;
    int m_selectedIndex = -1;
    int m_dropIndex = -1;          // insertion position under the cursor during drag-over
    std::string m_dragGroup;       // docking group (transfer between bars); empty — reorder only
    std::uint64_t m_nextTabId = 1; // counter of auto tab ids
    SelectionChangedCallback m_onSelectionChanged;
    ReorderCallback m_onReorder;
    TabClosedCallback m_onClose;
    TabMovedCallback m_onTabMoved;
    TabContextMenuCallback m_onTabContextMenu;
    TabDoubleClickCallback m_onTabDoubleClicked;
    TabCloseRequestCallback m_onTabCloseRequest;
};

} // namespace PandaUI
