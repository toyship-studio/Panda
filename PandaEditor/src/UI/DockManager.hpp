#pragma once

#include "Project/Settings/EditorSettings.hpp" // Panda::DockLayoutState (saving the layout)
#include "UI/Widgets/SplitView.hpp"

#include <PandaEditorKit/Dock.hpp> // Editor::Dock: the zones, and the dock a kind of window opens in
#include <PandaUI/PandaUI.hpp>

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace PandaUI {
class TabView;
}

namespace Editor {

class VisibilityStripView;
class IconButton;

// A dockable panel: a stable id (groundwork for serialization), the tab title, the icon for the strip,
// the content view and the current dock (Dock: the center is always present, the left, the right
// and the bottom ones are toggleable tabbed docks). The dock a panel is listed with is the one it
// opens in — the dock of its kind of window (Dock.hpp) — until the user moves it.
struct DockPanel {
    std::string id;
    std::string title;
    std::string icon;
    std::shared_ptr<PandaUI::View> content;
    Dock dock;
    bool open = true;     // false — the panel is closed (not in the dock; available via the strip and "+")
    bool inStrip = true;  // show the icon in the VisibilityStrip (the world tabs — false)
    bool closable = true; // a tab with a close button
    // A tab of a document (a world, an asset, a document of the registry): lives in the common
    // specification — rebuild, moving between docks and the menus work as for panels — but it does
    // not get into the strip and "+", and closing REMOVES it (does not switch it to open=false).
    bool transient = false;
    bool dirty = false; // the "unsaved" dot of the tab (setPanelDirty)
    // false — the tab stays in its dock: it is dragged to another place of the bar only and has
    // no "Dock ..." items (a world tab: the viewport lives in the center). Such a tab is what its
    // dock is for and opens before the tabs that can leave (openTransientPanel).
    bool movable = true;
    // false — a transient tab its owner reopens itself (the worlds of the project session): it
    // is not saved among the open tabs of the layout.
    bool restored = true;
};

// A button in the bar of the center dock, before its "+": a part of the document in front that
// is shown and hidden — the tree and the inspector of a world tab. The strip at the bottom of the
// window is for the panels of the docks; what lives inside a tab is switched in the bar of its
// dock, where the tab is (the editor actions at the right of the tab bar of VS Code).
struct TabToggle {
    std::string id;      // what a UI test finds the button by
    std::string icon;
    std::string tooltip;
    std::function<bool()> isOn;
    std::function<void()> toggle;
};

// Commands from the visibility strip — implemented by DockManager (it is the docking coordinator).
class VisibilityStripDelegate {
public:
    virtual ~VisibilityStripDelegate() = default;
    virtual void stripDidActivatePanel(const std::string &id) = 0;          // LMB: show panel/toggle dock
    virtual void stripDidRequestDock(const std::string &id, Dock dock) = 0; // RMB → Dock X: move
};

// Owns the editor layout and the docking (Zed-like). The Left/Right/Bottom docks are TabViews (a stack of
// panels as tabs; the bar is hidden with a single tab → a lone dock looks like a regular panel). Center is
// the viewport, fixed. The specification (panel→dock + order) lives here — groundwork for serializing
// the positions. maximize gives a zone the whole work area — between the toolbar and the strip, which
// stay: Play, Stop and the switch of the world tab are there — and does not change the visibility
// of the docks; a panel of another dock asked for (the strip, showPanel) ends it.
// The visibility strip is built from the specification and sends commands here: LMB to show/activate
// a panel (again — to hide the dock), RMB to move it.
class DockManager final : public VisibilityStripDelegate {
public:
    // Status text of the visibility strip (RAM/VRAM/CPU/GPU); EditorLayer calls it once every ~0.5 s.
    void setStripStatusText(const std::string &text);
    DockManager(
        std::shared_ptr<PandaUI::View> toolbar,
        std::shared_ptr<PandaUI::TabView> center, // the world tabs and the Game; DockManager adds the trailing
        std::vector<DockPanel> panels
    );

    std::shared_ptr<PandaUI::View> rootView() const {
        return m_root;
    }

    bool isVisible(Dock dock) const;          // effective: not hidden by the user AND the dock has panels
    bool userVisible(Dock dock) const;        // what the user asked for, whether the dock has panels or not
    void setVisible(Dock dock, bool visible); // hides/shows the whole dock
    // What a key or a menu item of the user does. While another zone is maximized the dock is
    // out of sight whatever its state: the zoom ends and the dock shows.
    void toggle(Dock dock);

    void maximize(Dock dock);                     // the zone over the work area (the same one again — restore)
    bool isMaximized() const {
        return m_zoomView != nullptr;
    }
    bool dockContaining(PandaUI::View *view, Dock &out) const;
    // Panel id of the dock's active tab (empty — no selection). Public for undo routing:
    // the active document = the selected tab of the dock that has the focus.
    std::string selectedPanelId(Dock dock) const;

    void setPanelDirty(const std::string &id, bool dirty); // "unsaved" indicator (dot) on the panel's tab
    void setPanelTitle(const std::string &id, std::string title); // the tab title (the file of its document)
    void setPanelIcon(const std::string &id, const std::string &icon); // the tab icon (what its document is)

    // --- The tabs of documents (transient). ---
    // The policy (which document, in which dock, deduplication) lives in the caller; docking is
    // here. Open: there is no panel with this id — it is added at the end of the dock and selected
    // (WITHOUT moving the focus: a file opened from the Content Browser leaves the keyboard there);
    // there is one — it is simply activated, and in its CURRENT dock (the user may have dragged the
    // tab — that is respected). Either way the tab comes into sight: a hidden dock shows, and a
    // zone maximized over the dock of the tab goes back to its place.
    void openTransientPanel(DockPanel panel, Dock dock);
    bool activateTransientPanel(const std::string &id); // shows/selects an existing one (false — no such panel)
    void closeTransientPanel(const std::string &id); // removes the tab entirely (the caller's replace policy)
    // What the close button of a tab does: a document with unsaved changes asks first, then the
    // tab goes (a panel stays available through the strip and "+"). false — no such open tab, a
    // tab that does not close, or the close was cancelled.
    bool closePanel(const std::string &id);
    bool panelExists(const std::string &id) const;
    // A tab was closed (close button/menu) — a transient is REMOVED by it.
    void setOnTransientClosed(std::function<void(const std::string &id)> callback);
    // Close gate of a transient tab (unsaved changes): false — the close is cancelled.
    // Does not concern regular panels (they are only hidden, there is nothing to lose).
    void setOnTransientCloseRequest(std::function<bool(const std::string &id)> callback);

    // Extra items of the "+" menu of every dock after the closed panels (the document types of
    // the editor: the settings of the project and of the editor): title + an action that opens the
    // item in the dock whose "+" was clicked.
    struct AddMenuItem {
        std::string title;
        std::function<void(Dock)> open;
    };
    void setAddMenuItemsProvider(std::function<std::vector<AddMenuItem>()> provider);
    // Extra items at the top of a tab's context menu (the file of the tab's document).
    void setTabMenuExtender(std::function<void(const std::string &panelId, PandaUI::Menu &menu)> extender) {
        m_tabMenuExtender = std::move(extender);
    }

    // The buttons of the strip say which panels show: the owner calls it after it changed the
    // visibility of a dock itself.
    void refreshStrip();
    // The toggles of the documents of the center (TabToggle): shown in the bar while `applies`
    // says the selected tab is such a document; refreshTabToggles shows what they say now — the
    // owner calls it after it changed what a toggle shows.
    void setTabToggles(std::vector<TabToggle> toggles, std::function<bool(const std::string &tabId)> applies);
    void refreshTabToggles();

    // Saving/restoring the layout: panels+order, dock visibility, split weights, active tabs, the
    // focused dock.
    Panda::DockLayoutState captureLayout() const;
    void applyLayout(const Panda::DockLayoutState &state); // an invalid (empty) state is ignored
    // The active tab of every dock from the state, again: the open tabs of documents are restored after
    // applyLayout and each one selects itself as it opens — the saved selection is put back on top.
    void applySelection(const Panda::DockLayoutState &state);
    // The keyboard focus into the active tab of the dock (the saved focused dock after a restore).
    void focusDock(Dock dock);

    // Shows a panel WITHOUT a toggle (navigation/jumps from the UI): a closed one is reopened,
    // a hidden dock is revealed, the tab is selected; an already active one gets the focus.
    void showPanel(const std::string &id);
    // The dock a panel lives in: whether it is on screen, and off the screen again — for who
    // brought a panel without being asked and takes it back (the output of a build before Play).
    bool isDockOfPanelVisible(const std::string &id) const;
    void hideDockOfPanel(const std::string &id);

    // VisibilityStripDelegate.
    void stripDidActivatePanel(const std::string &id) override;
    void stripDidRequestDock(const std::string &id, Dock dock) override;

private:
    void rebuild(); // lays specification panels out into TabView docks + visibility of empty ones + strip
    void applyDockVisibility(Dock dock);
    bool hasPanels(Dock dock) const;
    int tabIndexOf(const std::string &id) const;       // index of the panel's tab within its dock
    DockPanel *findPanel(const std::string &id);
    const DockPanel *findPanel(const std::string &id) const;
    std::shared_ptr<PandaUI::TabView> dockTabView(Dock dock) const;
    std::shared_ptr<PandaUI::View> dockZone(Dock dock) const; // the zone view (for maximize/dockContaining)
    void restoreMaximized();
    void panelClosed(Dock dock, int tabIndex); // the tab was closed with the close button → mark as closed
    // Single point of closing a panel by id: transient — full removal (+ callback), others — open=false.
    // The dock rebuild is done by the caller.
    void closePanelInternal(const std::string &id);
    bool allowClose(const std::string &id); // gate of transient tabs (m_onTransientCloseRequest)
    // id BY VALUE: it is called from the lambdas of strip/menu buttons, which rebuild→refreshStrip destroys
    // in the course of the call — a reference to the string captured in the lambda would dangle (the
    // "appeared but not selected" bug).
    void reopenPanel(std::string id, Dock dock); // returns a closed panel to a dock (strip / "+")
    // Drag-and-drop of tabs (the common TabView D&D, group "docks"). Stable tab-id ↔ panel id —
    // so that move/reorder find the panel regardless of dock rebuilds.
    void tabReordered(Dock dock, int toIndex);                          // reorder within a dock → syncs m_panels
    void tabMovedToDock(Dock dock, std::uint64_t tabId, int destIndex); // a tab is moved into this dock
    void movePanelTo(const std::string &id, Dock dock, int destIndex);  // repositions a panel in the specification
    std::uint64_t tabIdForPanel(const std::string &id) const;
    std::string panelForTabId(std::uint64_t tabId) const;
    void showAddMenu(Dock dock, PandaUI::View *anchor);         // "+" → menu of closed panels
    void showTabMenu(Dock dock, int tabIndex, PandaUI::Point position); // RMB on a tab: close / move / maximize
    std::shared_ptr<PandaUI::View> makeDockTrailing(Dock dock); // trailing of the tab bar: [+] [fullscreen]
    std::shared_ptr<IconButton> maxButton(Dock dock) const;     // the dock's fullscreen button (icon change)

    std::shared_ptr<PandaUI::Panel> m_root;
    std::shared_ptr<SplitView> m_workspace;    // [Left | centerColumn | Right]
    std::shared_ptr<SplitView> m_centerColumn; // [Center | Bottom]
    std::shared_ptr<PandaUI::TabView> m_leftDock, m_rightDock, m_bottomDock;
    std::shared_ptr<PandaUI::TabView> m_center;                                   // the viewport (fixed)
    std::shared_ptr<IconButton> m_leftMax, m_rightMax, m_bottomMax, m_centerMax; // dock fullscreen buttons
    std::shared_ptr<VisibilityStripView> m_strip;

    std::vector<DockPanel> m_panels;
    std::unordered_map<std::string, std::uint64_t> m_panelTabId; // stable tab-id of a panel (tab moves)
    std::uint64_t m_nextTabId = 1; // continuation of the id space for transient panels
    bool m_leftUserVisible = true, m_rightUserVisible = true, m_bottomUserVisible = true;
    bool m_inRebuild = false; // suppresses refreshStrip from onSelectionChanged during rebuild
    // The tabs in the order they were last shown, the latest at the end: when the selected tab of
    // a dock closes, the one shown before it takes its place (not the first of the row).
    std::vector<std::string> m_shownOrder;
    void noteShown(const std::string &id);
    std::string lastShownIn(Dock dock) const; // empty — none of the open tabs of the dock was shown yet
    std::function<void(const std::string &)> m_onTransientClosed;
    std::function<bool(const std::string &)> m_onTransientCloseRequest;
    std::vector<TabToggle> m_tabToggles;
    std::function<bool(const std::string &)> m_tabTogglesApply;
    std::shared_ptr<PandaUI::Panel> m_tabToggleGroup; // in the bar of the center, before "+"
    std::vector<std::shared_ptr<IconButton>> m_tabToggleButtons;
    std::function<std::vector<AddMenuItem>()> m_addMenuItems;
    std::function<void(const std::string &, PandaUI::Menu &)> m_tabMenuExtender;

    // maximize: the zone moves into a host that covers the work area.
    std::shared_ptr<PandaUI::Panel> m_maximizeHost;
    std::shared_ptr<PandaUI::View> m_zoomView;
    PandaUI::View *m_zoomHome = nullptr;
    Dock m_maximizedDock = Dock::Center;
};

} // namespace Editor
