#pragma once

#include "UI/Panels/ContentBrowserView.hpp"
#include "UI/Panels/CMakePanel.hpp"
#include "UI/Panels/OutputPanel.hpp"
#include "UI/Panels/HierarchyPanel.hpp"
#include "UI/Panels/SettingsSectionsView.hpp"
#include "UI/Panels/StatisticsPanel.hpp"
#include "UI/Documents/EntityEditorView.hpp"
#include "UI/Panels/ProfilerPanel.hpp"
#include "UI/Panels/Toolbar.hpp"
#include "UI/Panels/ViewportPanel.hpp"
#include "UI/Panels/GameViewportView.hpp"
#include "UI/Documents/WorldEditorView.hpp"
#include <PandaEditorKit/Widgets/EditorView.hpp>
#include "UI/DockManager.hpp"
#include "UI/EditorTabs.hpp"
#include "UI/SelectionHistory.hpp"
#include "UI/Commands.hpp"

#include <PandaEditorKit/Document.hpp>
#include <PandaEditorKit/EditorExtensions.hpp>
#include <PandaEditorKit/EditorHost.hpp>

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

namespace Panda {
class World;
class CommandHistory;
class EditorLayer;
class WorldFile;
enum class PlayFrom;
} // namespace Panda

namespace Editor {

class AssetActions;
class EntityActions;
class ExportWindow;
class SettingsWindow;
enum class SettingsPage;
class WorldTabs;

// The on-screen frames of the two views of a world tab (points): what the engine renders into,
// which of them the tab shows — the Game (true) or the World view — and whether it is on screen
// this frame (the tab of the active world is in front).
struct ViewportSurfaces {
    PandaUI::Rect scene;
    PandaUI::Rect game;
    bool showsGame = false;
    bool visible = false;
};

// The editor COORDINATOR — the workspace of an open project: it builds the chrome (the panels, the
// docks, the tabs), keeps it in step with the application once a frame and is the host of the
// editor parts of packages (Editor::EditorHost, PandaEditorKit). The window: the files of the
// project on the left (the Content Browser), the tabs of the documents in the center — a world
// tab is its tree, its Scene and the inspector of its selection (WorldEditorView) —, the output of
// the builds under them, hidden until asked for. The panels read the engine DIRECTLY (entities by
// UUID from World, assets from the registry, the selection — Editor::selection()); there is no
// intermediate view-model. What the user does goes to the part it belongs to, each the Output of
// its panels: the entities — EntityActions, the assets — AssetActions, the open worlds —
// WorldTabs, the builds — Panda::ProjectBuilds; the toolbar and the viewport overlay are answered
// here. What a part needs of the application — the open worlds, Save, Play — it asks of the
// application itself (Panda::EditorLayer), with no interface in between.
class EditorController final : public Editor::EditorHost,
                               public ViewportPanelOutput,
                               public ToolbarOutput,
                               public EditorTabsHost {
public:
    explicit EditorController(Panda::EditorLayer &app);
    ~EditorController() override; // unbinds the process host (Editor::setEditorHost(nullptr))

    std::shared_ptr<PandaUI::View> rootView() const {
        return m_root;
    }

    // ---- The world the panels show. The application tells when it is another one.
    void setWorld(Panda::World *world);       // a project opened: the world of the panels, the assets of the project
    void setActiveWorld(Panda::World *world); // Play / Stop / another world in front: the panels show this one
    // The document in front: its name, and `root` — the root entity of its world, the one tree the
    // Hierarchy shows (0 — all of the world under its name: Play).
    void setWorldDisplayName(const std::string &name, Panda::UUID root);
    // The game is in a world the tab did not show (the start world, a world a script went to):
    // its tree starts with the root of that world open, as in a tab of its own.
    void openWorldRoots();
    // Another world, another project or none: the navigation history points at what is gone — it
    // is cleared; a viewport session of the previous world ends.
    void worldContextChanged();
    // The active world is about to give its place to another one: what its tab shows of it — the
    // selection, the open branches of the tree — is kept with its tab, and comes back when the tab
    // does (worldDidActivate).
    void worldWillDeactivate();
    void worldDidActivate();

    // ---- Once a frame, from the application.
    void syncSelection();      // what the viewport selected or moved → the panels and the tabs
    void syncWorldStructure(); // the game created or destroyed entities → the Hierarchy, by the structure version
    void updateChromeFromState(bool isEditMode); // the toolbar, the world tabs, the unsaved dots of the tabs
    void setFrameStatistics(
        int fps, uint32_t drawCalls3d, uint32_t shadowDrawCalls, uint32_t drawCalls2d, uint32_t quads,
        uint32_t uiLayouts
    );
    void collectExtensionStatistics();                   // the statistics sections of the editor parts
    void updateProfilerPanel();                          // rereads the snapshot of Foundation::Profiler
    void setStripStatusText(const std::string &text);    // RAM / VRAM / CPU / GPU in the visibility strip

    // ---- The viewports: the engine pushes the output textures in and reads the frames out
    // (EditorViewports: the Scene and the Game surfaces).
    void setViewportSceneTexture(PandaUI::TextureHandle texture, bool flip) {
        if (m_viewportView) { m_viewportView->setSceneTexture(texture, flip); }
    }
    void setGameViewportTexture(PandaUI::TextureHandle texture, bool flip) {
        if (m_gameView) { m_gameView->setTexture(texture, flip); }
    }
    PandaUI::Rect viewportSceneFrame() const {
        return m_viewportView ? m_viewportView->sceneWorldFrame() : PandaUI::Rect();
    }
    ViewportSurfaces viewportSurfaces(); // once a frame: it also follows the focus of the surfaces
    // What the Scene surface collected since the last frame for the editor camera, the gizmo and
    // the tools.
    SceneNavigation takeSceneNavigation() {
        return m_viewportView ? m_viewportView->takeSceneNavigation() : SceneNavigation{};
    }
    ScenePointer takeScenePointer() {
        return m_viewportView ? m_viewportView->takeScenePointer() : ScenePointer{};
    }
    void setGizmoVisible(bool visible) {
        if (m_viewportView) { m_viewportView->setGizmoVisible(visible); }
    }
    void setGizmoActive(bool active) {
        if (m_viewportView) { m_viewportView->setGizmoActive(active); }
    }
    void setViewportToolCapture(bool capture) { // a viewport tool takes the left button over
        if (m_viewportView) { m_viewportView->setToolCapture(capture); }
    }
    void setViewportHelperLines(std::vector<Panda::HelperLine> lines) {
        if (m_viewportView) { m_viewportView->setHelperLines(std::move(lines)); }
    }
    // The Game: what its surface says (GameViewportView::setMessage; empty — nothing), the
    // keyboard focus of the game.
    void setGameViewportMessage(const std::string &text, bool overFrame) {
        if (m_gameView) { m_gameView->setMessage(text, overFrame); }
    }
    bool isGameViewportFocused() const {
        return m_gameView && m_gameView->isFocused();
    }
    void focusGameView();  // the keyboard focus to the Game surface (a click on the game)
    // The Game surface is what a press at this point of the window reaches: nothing of the editor
    // lies over it there (a menu, a popup, a dialog).
    bool isGameUnderPointer(PandaUI::Point position) const;
    // The middle of the world tab: the Game, with the focus — Play, Window → Game, the switch of the
    // toolbar; or the World view — Stop. The tab of the active world comes forward either way,
    // and each of the two comes with the panels it was left with (showView).
    void openGameView();
    void showWorldView();
    // The output of the build Play waits for: the CMake panel comes for the build, and goes again
    // when the build has made the game — nobody asked for the panel, and it would lie over the
    // frame of the game. A build that failed leaves it, with the errors.
    void showBuildBeforePlay();
    void buildBeforePlayEnded(bool built);
    // The project is about to go: the tabs of its assets close, the history of the selection is
    // forgotten, the panels show that nothing is selected.
    void projectWillClose();
    // What the inspector shows changed without the world changing (the script build was loaded, a
    // script or a row of a list was added): the form reads the selected entities again.
    void refreshInspector();

    // ---- What else the application tells the chrome.
    void thumbnailDidBecomeReady(Panda::AssetId assetId); // the cell of the asset in the Content Browser follows
    void refreshAssetPanels();                            // the Content Browser rereads the registry
    // Files of the file manager dropped where no view takes them: into the folder the Content
    // Browser shows (AssetActions::contentDidRequestImportFiles).
    void importFiles(const std::vector<Panda::path_t> &files);
    // The registries of the editor gained entries (the editor parts of a project's modules were
    // loaded): what is built from them is built again.
    void extensionsChanged();
    void setUpdateStatus(const UpdateIndicatorModel &model); // the editor updater → the indicator of the toolbar
    void settingsFileReloaded(Panda::SettingsScope scope);   // settings.json / project.json was reread: its page follows
    // The second window of the editor — the Settings or the export of the game, one at a time:
    // opening one closes the other. The layer tells when the user closed the window and when it
    // got or lost the keyboard.
    void showExportWindow();
    void closeAuxiliaryWindow();
    void auxiliaryWindowFocusChanged(bool focused);
    // The docking layout (kept in the editor session by the layer).
    Panda::DockLayoutState captureDockLayout() const;
    void applyDockLayout(const Panda::DockLayoutState &state);

    // ---- What the commands of the application and the MCP server ask.
    // A panel in front by its id ("contentBrowser", "output", "cmake", "statistics", "profiler") —
    // or a part of the world tab ("hierarchy", "inspector"): the tab of the active world comes
    // forward and shows it. false — no such panel.
    bool showPanel(const std::string &id);
    void openKeymap(); // the Keymap page of the Settings window
    // File → New: the entities go to the root of the open world, the assets into the folder the
    // Content Browser shows. The same lists as in the context menus of the two panels.
    CreateActions newEntityActions();
    CreateActions newAssetActions();

    // ---- The parts of the workspace, and what they ask of it.
    EntityActions &entities() {
        return *m_entityActions;
    }
    WorldTabs &worldTabs() {
        return *m_worldTabs;
    }
    PandaUI::Context *context() const; // where a dialog is shown; nullptr — the chrome is in no window yet
    Panda::path_t contentDirectory(); // the folder the Content Browser shows; empty — no project
    PandaUI::Rect hierarchyFrame() const;
    // The selection (Editor::selection()) and, at once, the panels that show it.
    void selectEntities(const std::vector<Panda::UUID> &ids);
    void selectAssets(const std::vector<Panda::AssetId> &ids);
    // What is selected, or something about it (a name, a component), changed: the panels read it
    // again.
    void selectionChanged();
    // The Transform fields of the inspector already show the transform of the selection (the edit
    // was made in them): the per-frame sync does not refresh them under the caret.
    void transformShown();
    // The file items of a context menu (a tab, an asset): the path, the external editor, the
    // file manager. Nothing is added for an empty path.
    void addFileItems(PandaUI::Menu &menu, const std::filesystem::path &file);

    // Editor::EditorHost — the host of the editor parts of packages.
    std::string assetTitle(Panda::AssetId id) override;
    bool isBuiltinAsset(Panda::AssetId id) override;
    Panda::CommandHistory &assetUndoStack(Panda::AssetId id) override;
    void clearAssetUndoStack(Panda::AssetId id) override;
    void openAsset(Panda::AssetId id) override;
    void revealAsset(Panda::AssetId id) override;
    void revealEntity(Panda::UUID id) override;
    void selectEntity(Panda::UUID id) override;
    const char *assetIcon(Panda::AssetId id) override;
    PandaUI::TextureHandle assetThumbnail(Panda::AssetId id) override;
    PandaUI::FontFamily assetFont(Panda::AssetId id) override;
    void pickAsset(
        PandaUI::Context *context, PandaUI::Point at, const std::string &kind, std::function<void(uint32_t)> onPick
    ) override;
    std::optional<Panda::path_t> openFileDialog() override;
    // The viewport editing mode (border + banner + Stop): the owner of the state is the
    // coordinator; document is the target of Undo from the viewport, closing its tab ends
    // the session; onStop is the exit from the mode (the banner's Stop button, closing the tab).
    void beginViewportEditing(
        const std::string &title, Panda::AssetId document, std::function<void()> onStop
    ) override;
    void endViewportEditing() override;
    void refreshFromWorld() override; // the panels and the tabs reread the world (a structural edit, an undo)
    void refreshAssetEditors(Panda::AssetId id) override;
    Panda::TypeContext &settings(Panda::SettingsScope scope) override;
    void commitSettings(Panda::SettingsScope scope, Foundation::Shared<Panda::WorldCommand> command) override;
    void openSettings(Panda::SettingsScope scope, const std::string &section = {}) override;
    void showMain(const std::string &component) override;
    void restartEditor() override;
    void openInExternalEditor(const Panda::path_t &path, int line = 0, int column = 0) override;
    Panda::path_t scriptSource(const std::string &className) override;

    // ViewportPanelOutput.
    void viewportDidRectSelect(
        PandaUI::Point start, PandaUI::Point current, bool additive, RectSelectPhase phase
    ) override;
    void viewportDidPickGizmo(int mode) override;
    void viewportDidResetCamera() override;
    void viewportDidPickCameraWay(bool orbit) override;
    void viewportDidPickSpace(bool worldSpace) override;
    void viewportDidDropAssets(const std::vector<std::uint32_t> &assetIds, const std::string &kind) override;
    void viewportDidRequestDisplayOptions(PandaUI::View *anchor) override;
    void viewportDidRequestStopEditing() override;

    // ToolbarOutput.
    void toolbarDidTapPlay() override;
    void toolbarDidPickPlay(bool startWorld) override;
    void toolbarDidTapStop() override;
    void toolbarDidSelectView(bool game) override;
    void toolbarDidSave() override;
    void toolbarDidExport() override;
    void toolbarDidUndo() override;
    void toolbarDidRedo() override;
    void toolbarDidNavigateBack() override;
    void toolbarDidNavigateForward() override;
    void toolbarDidActivateUpdate() override;
    void toolbarDidDismissUpdate() override;

    // EditorTabsHost: what the tabs of documents ask (EditorTabs.hpp).
    void tabsAssetTabClosed(Panda::AssetId id) override;
    void tabsAssetTabOpened(Panda::AssetId id) override;
    void tabsDocumentClosed(Document *document) override;
    bool tabsSaveAsset(Panda::AssetId id) override;

private:
    void buildLayout();
    void registerDocumentTypes(); // the Plugins and UI Gallery tabs in the "+" menu of a dock
    // The commands of the workspace (EditorControllerCommands.cpp) and what they do.
    void registerCommands();
    void registerEditorCommands();
    void registerContentBrowserCommands();
    void registerWindowCommands();
    void registerCameraCommands();
    void registerEntityCommands();
    void registerInstanceCommands();
    void registerToolCommands();
    void registerPlayCommands();
    void registerPanelCommands();
    // `run` answers whether the command applied; an action applies whenever a project is open.
    void addCommand(
        const std::string &id,
        const char *group,
        const std::string &label,
        std::function<bool()> run,
        CommandScope scope = CommandScope::Editor
    );
    void addAction(const char *id, const char *group, const char *label, std::function<void()> run);
    // Play as the user asks for it: it says what is missing — the scripts of the project, the
    // start world — and builds the scripts that changed first.
    void play(Panda::PlayFrom from);
    void saveActiveDocument(); // Save: the document of the tab in focus
    void undo();               // on the stack of the active document (activeDocument)
    void redo();
    void openPlugins();   // the Plugins tab in the center dock
    void openUiGallery(); // the UI Gallery tab in the center dock
    void showCommandPalette();
    void showGoTo(); // the palette of the entities of the world and the assets of the project
    bool worldHasKeyboard() const;
    std::vector<Panda::UUID> entitiesOfTree(); // what Select All selects
    int liveEntityCount() const; // the entities of the world the panels show, tombstones aside
    bool maximizeFocusedDock();
    bool closeFocusedTab();
    // The document that undo/redo is addressed to (the document model): the selected document tab
    // of the dock with the focus, the document of the active viewport session (brush strokes go
    // into its stack), else the world.
    Document *activeDocument();
    Document *m_lastUndoDocument = nullptr; // survives the focus loss caused by form rebuilds
    void showDisplayOptions(PandaUI::View *anchor); // the viewport section of the editor scope in a popover
    void refreshStatistics();                   // entity count → the statistics panel
    // The tree and the inspector of the world tab, shown or hidden: by their two buttons in the
    // bar of the tab (showTabToggles: at the right of the tab bar while a world tab is in front —
    // the strip of the window is for the panels of the docks), by the Window menu and by a key.
    void setTreeVisible(bool visible);
    void setInspectorVisible(bool visible);
    void showTabToggles(); // the two buttons, with the keys of the keymap in their tooltips
    // What is open around the middle of the world tab — the docks of the window, the tree and the
    // inspector of the tab — belongs to what the middle shows. The World view and the Game each
    // keep the panels they were left with: the game may have the whole window while the world
    // keeps its tree and its inspector, and Play and Stop go from one to the other without a
    // panel to hide or to bring back. The Game has panels of its own once they differ from the
    // World view's; until then it shows with what is open.
    using SidePanels = Panda::SidePanelsState;
    SidePanels shownSidePanels() const;
    void showSidePanels(const SidePanels &panels);
    void showView(bool game);               // the middle of the world tab, with the panels of that view
    SidePanels m_worldPanels;               // of the World view, kept while the Game shows
    std::optional<SidePanels> m_gamePanels; // of the Game, kept while the World view shows
    bool m_buildPanelCame = false;          // the CMake panel was brought by the build Play waits for
    // Back and Forward of the toolbar select again what was selected in the world in front.
    void navigateSelection(int step);
    void showSelectionHistory(); // the two buttons follow
    SelectionHistory m_selectionHistory;

    // The host of the editor parts (Editor::editorHost()) is this coordinator. The first member: it is set
    // BEFORE the panels are built, otherwise an AssetWell with a thumbnail (Settings → Environment Map)
    // would access the host before it exists.
    struct HostBinding final {
        explicit HostBinding(Editor::EditorHost *host) {
            Editor::setEditorHost(host);
        }
        ~HostBinding() {
            Editor::setEditorHost(nullptr);
        }
    };
    HostBinding m_hostBinding;
    Panda::EditorLayer &m_app; // the application: its documents, its viewports, Save / Play / builds
    // Before the panels: they are built with these as their outputs.
    std::unique_ptr<EntityActions> m_entityActions;
    std::unique_ptr<AssetActions> m_assetActions;
    Panda::path_t m_contentProject; // the project the Content Browser was last refreshed for
    Panda::World *m_panelsWorld = nullptr; // the world shown by the panels (editing or playing)
    uint64_t m_lastStructureVersion = 0;   // snapshot of World::getStructureVersion for syncWorldStructure
    std::uint64_t m_lastSelectionVersion = 0; // the version of the selection the panels show (syncSelection)
    std::uint64_t m_lastTransformVersion = 0; // transform version at the last push/edit (gizmo↔Inspector sync)
    // Cache of the toolbar enable states (init = the buttons' default enabled) — pushed to the View only
    // on change.
    bool m_tbCanUndo = true, m_tbCanRedo = true, m_tbCanPlay = true, m_tbCanStop = true;
    bool m_tbShowsGame = false, m_tbCanSwitchView = true;
    bool m_tbPlaysStartWorld = false; // the choice of the Play menu the toolbar shows
    std::string m_tbStartWorld;       // …and the start world it names (as project.json has it)
    uint64_t m_shownWorldFiles = 0;   // AssetHandlerEditor::worldFilesVersion the icons of worlds were shown at
    bool m_shownEditMode = true; // what the tabs were last told: editing, or the game plays
    std::shared_ptr<HierarchyPanelView> m_hierarchyView;
    std::shared_ptr<ContentBrowserView> m_contentView;
    std::shared_ptr<ToolbarPanelView> m_toolbarView;
    std::shared_ptr<OutputPanelView> m_outputView;
    std::shared_ptr<CMakePanelView> m_cmakeView;
    std::shared_ptr<StatisticsPanelView> m_statisticsView;
    std::shared_ptr<ProfilerPanelView> m_profilerView;
    std::shared_ptr<ViewportPanelView> m_viewportView;
    std::shared_ptr<GameViewportView> m_gameView; // the surface of the Game: the middle of the world tab while it shows the game
    // The form of the selected entities: the right column of the world tab, and what it was built for.
    std::shared_ptr<EntityEditorView> m_inspectorView;
    std::vector<Panda::UUID> m_inspectorEntities;
    Panda::World *m_inspectorWorld = nullptr;
    // What a world tab shows — the tree, the Scene, the inspector; lives in the tab of the active world.
    std::shared_ptr<WorldEditorView> m_worldView;
    std::shared_ptr<PandaUI::View> m_root;
    std::unique_ptr<DockManager> m_dockManager;
    std::unique_ptr<EditorTabs> m_editorTabs; // the tabs of documents (after m_dockManager)
    std::unique_ptr<WorldTabs> m_worldTabs;   // a tab per open world; the world view lives in the tab of the active one
    // The active viewport editing session: null — no mode (the panel has no border);
    // the session document is the target of Undo from the viewport.
    std::function<void()> m_viewportEditingStop;
    Panda::AssetId m_viewportEditingDocument = 0;
    // The second window: the one that is open gives its place, then `show` opens the other.
    void replaceAuxiliaryWindow(std::function<void()> show);
    void showSettings(SettingsPage page, const std::string &section = {});

    std::unique_ptr<SettingsWindow> m_settings; // the Settings window: its pages and their documents
    std::unique_ptr<ExportWindow> m_export;     // the Export window
    Commands &m_commands; // the registry of the editor: the workspace adds its commands to it
};

} // namespace Editor
