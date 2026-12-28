// The commands of the workspace (UI/Commands.hpp): what the menus, the command palette, the keys and
// an agent run by name. The order here is the order of the palette, and of two commands on one key
// the first that applies runs.

#include "UI/EditorController.hpp"

#include "App/EditorLayer.hpp"
#include "Project/Loader/AssetHandlerEditor.hpp"
#include "UI/AssetActions.hpp"
#include "UI/EditorDialogs.hpp"
#include "UI/EntityActions.hpp"
#include "UI/ExportWindow.hpp"
#include "UI/SettingsWindow.hpp"

#include <Panda/GameLogic/Entity.hpp>
#include <Panda/GameLogic/World.hpp>
#include <PandaEditorKit/Selection.hpp>
#include <PandaEditorKit/Widgets/ObjectIcons.hpp>
#include <PandaEditorKit/Widgets/Picker.hpp>
#include <PandaUI/Runtime/Context.hpp>

#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace Editor {

using namespace PandaUI;

using EntityIds = std::vector<Panda::UUID>;

void EditorController::registerCommands() {
    m_commands.setWorldScopeTest([this] { return worldHasKeyboard(); });
    registerEditorCommands();
    registerContentBrowserCommands();
    registerWindowCommands();
    registerCameraCommands();
    registerEntityCommands();
    registerInstanceCommands();
    registerToolCommands();
    registerPlayCommands();
    registerPanelCommands();
}

// The workspace is the open project's: without one its commands do not apply.
void EditorController::addCommand(
    const std::string &id, const char *group, const std::string &label, std::function<bool()> run, CommandScope scope
) {
    const auto handler = [this, run = std::move(run)] { return m_app.project().hasOpenedProject() && run(); };
    m_commands.add(id, group, label, handler, scope);
}

void EditorController::addAction(const char *id, const char *group, const char *label, std::function<void()> run) {
    addCommand(id, group, label, [run = std::move(run)] {
        run();
        return true;
    });
}

void EditorController::registerEditorCommands() {
    addAction("file.save", "File", "Save", [this] { saveActiveDocument(); });
    addAction("edit.undo", "Edit", "Undo", [this] { undo(); });
    addAction("edit.redo", "Edit", "Redo", [this] { redo(); });
    addAction("settings.open", "Settings", "Open Settings", [this] { openSettings(Panda::SettingsScope::Editor); });
    addAction("settings.openProject", "Settings", "Open Project Settings", [this] {
        openSettings(Panda::SettingsScope::Project);
    });
    addAction("keymap.open", "Settings", "Open Keymap", [this] { openKeymap(); });
    addAction("palette.show", "Editor", "Command Palette", [this] { showCommandPalette(); });
    addAction("goto.show", "Editor", "Go to Asset or Entity", [this] { showGoTo(); });
    addAction("file.import", "File", "Import Files", [this] {
        if (m_assetActions) { m_assetActions->contentDidRequestImportDialog(m_contentView->currentDirectory()); }
    });
}

// The keys of the entities and of Find in Hierarchy mean the files while the keyboard is in the
// Content Browser: the same chords, registered first.
void EditorController::registerContentBrowserCommands() {
    const auto add = [this](const char *id, const char *group, const char *label, std::function<bool()> run) {
        addCommand(id, group, label, [this, run = std::move(run)] { return m_contentView->hasKeyboard() && run(); });
    };
    add("contentBrowser.search", "Editor", "Find in Content Browser", [this] {
        m_contentView->focusSearch();
        return true;
    });
    add("contentBrowser.delete", "Assets", "Delete", [this] { return m_contentView->requestDeleteSelection(); });
    add("contentBrowser.rename", "Assets", "Rename", [this] { return m_contentView->requestRenameSelection(); });
    add("contentBrowser.duplicate", "Assets", "Duplicate", [this] {
        return m_contentView->requestDuplicateSelection();
    });
    // The rows of its list, larger and smaller: tall rows show the pictures of the assets.
    add("contentBrowser.zoomIn", "Assets", "Larger Rows of the List", [this] { return m_contentView->zoomList(+1); });
    add("contentBrowser.zoomOut", "Assets", "Smaller Rows of the List", [this] { return m_contentView->zoomList(-1); });
}

// The parts of the window, shown and hidden: the files, the tree and the inspector of the world
// tab, the output under the center, the documents at the right of it.
void EditorController::registerWindowCommands() {
    const auto toggleDock = [this](Dock dock) {
        m_dockManager->toggle(dock);
        m_dockManager->refreshStrip();
    };
    addCommand("hierarchy.search", "Editor", "Find in Hierarchy", [this] {
        if (!showPanel("hierarchy")) { return false; }
        m_hierarchyView->focusSearch();
        return true;
    });
    addCommand("tab.close", "Window", "Close Tab", [this] { return closeFocusedTab(); });
    addCommand("dock.toggleFullscreen", "Window", "Toggle Fullscreen of the Panel", [this] {
        return maximizeFocusedDock();
    });
    addAction("window.toggleFiles", "Window", "Toggle Files", [toggleDock] { toggleDock(Dock::Left); });
    addAction("window.toggleHierarchy", "Window", "Toggle Hierarchy", [this] {
        setTreeVisible(!m_worldView->isTreeVisible());
    });
    addAction("window.toggleInspector", "Window", "Toggle Inspector", [this] {
        setInspectorVisible(!m_worldView->isInspectorVisible());
    });
    addAction("window.toggleBottomPanel", "Window", "Toggle Bottom Panel", [toggleDock] { toggleDock(Dock::Bottom); });
    addAction("window.toggleRightPanel", "Window", "Toggle Right Panel", [toggleDock] { toggleDock(Dock::Right); });
    // The middle of the world tab: the switch of the toolbar, by name.
    addAction("window.world", "Window", "World", [this] { showWorldView(); });
    addAction("window.game", "Window", "Game", [this] { openGameView(); });
    addAction("window.plugins", "Window", "Plugins", [this] { openPlugins(); });
    addAction("help.uiGallery", "Help", "UI Gallery", [this] { openUiGallery(); });
}

void EditorController::registerCameraCommands() {
    addAction("camera.focusSelection", "View", "Focus Selection", [this] { m_app.focusSelection(); });
    addAction("camera.reset", "View", "Reset Camera", [this] { m_app.resetCamera(); });
    addAction("camera.toggleOrbit", "View", "Toggle Orbit Camera", [this] {
        m_app.setCameraOrbiting(!m_app.isCameraOrbiting());
    });
}

// The keys of these work only where the world has the keyboard (worldHasKeyboard).
void EditorController::registerEntityCommands() {
    const auto add = [this](const char *id, const char *label, std::function<bool()> run) {
        addCommand(id, "Entity", label, std::move(run), CommandScope::World);
    };
    using Run = std::function<void(const EntityIds &)>;
    const auto addForSelected = [this, &add](const char *id, const char *label, Run run) {
        add(id, label, [this, run = std::move(run)] {
            const EntityIds ids = m_entityActions->targetIds();
            if (ids.empty()) { return false; }
            run(ids);
            return true;
        });
    };
    addForSelected("entity.delete", "Delete", [this](const EntityIds &ids) {
        m_entityActions->hierarchyDidRequestDelete(ids);
    });
    addForSelected("entity.duplicate", "Duplicate", [this](const EntityIds &ids) {
        m_entityActions->hierarchyDidRequestDuplicate(ids);
    });
    addForSelected("entity.copy", "Copy", [this](const EntityIds &ids) {
        m_entityActions->hierarchyDidRequestCopy(ids);
    });
    addForSelected("entity.cut", "Cut", [this](const EntityIds &ids) {
        m_entityActions->hierarchyDidRequestCopy(ids); // the text goes to the clipboard, the entities go
        m_entityActions->hierarchyDidRequestDelete(ids);
    });
    add("entity.paste", "Paste", [this] {
        if (!m_panelsWorld) { return false; }
        m_entityActions->hierarchyDidRequestPaste();
        return true;
    });
    add("entity.rename", "Rename", [this] {
        Panda::Entity entity = m_entityActions->primaryTarget();
        if (!entity.isValid()) { return false; }
        m_entityActions->hierarchyDidRequestRename(entity.getId());
        return true;
    });
    add("entity.selectAll", "Select All", [this] {
        const EntityIds ids = entitiesOfTree();
        if (ids.empty()) { return false; }
        selectEntities(ids);
        return true;
    });
    add("entity.deselect", "Deselect All", [this] {
        if (!selection().hasEntities()) { return false; }
        selectEntities({});
        return true;
    });
}

// The entities of the tree of the world: in Play the game may have made more beside it.
std::vector<Panda::UUID> EditorController::entitiesOfTree() {
    EntityIds ids;
    if (!m_panelsWorld) { return ids; }
    Panda::Entity root = m_entityActions->documentRoot();
    for (auto handle : m_panelsWorld->getAllEntitiesWith<Panda::IdComponent>()) {
        Panda::Entity entity = m_panelsWorld->entity(handle);
        if (!m_panelsWorld->isValidEntt(handle)) { continue; }
        if (root.isValid() && !(entity == root) && !root.isAncestorOf(entity)) { continue; }
        ids.push_back(entity.getId());
    }
    return ids;
}

// Worlds placed in worlds (context/instances.md): what the menus of the Hierarchy and of the
// entity form do, by name — for the palette, a key and an agent. They act on the selection: the
// first selected entity, and for Revert and Apply the whole instance it is a part of.
void EditorController::registerInstanceCommands() {
    addCommand("world.saveSelection", "World", "Save Selection as World", [this] {
        Panda::Entity entity = m_entityActions->primaryTarget();
        if (!entity.isValid()) { return false; }
        m_entityActions->saveAsWorld(entity.getId());
        return true;
    });
    addCommand("instance.unpack", "Instance", "Unpack Instance", [this] {
        const EntityIds ids = m_entityActions->targetIds();
        if (ids.empty()) { return false; }
        m_entityActions->unpackInstances(ids);
        return true;
    });
    addCommand("instance.openWorld", "Instance", "Open World of Selection", [this] {
        Panda::Entity entity = m_entityActions->primaryTarget();
        if (!Panda::Instances::instanceRoot(entity).isValid()) { return false; }
        m_entityActions->openWorldOf(entity.getId());
        return true;
    });
    // The instance of the selection: the one it is a part of, or the one it was added to.
    const auto addForInstance = [this](const char *id, const char *label, std::function<void(Panda::UUID)> run) {
        addCommand(id, "Instance", label, [this, run = std::move(run)] {
            Panda::Entity primary = m_entityActions->primaryTarget();
            Panda::Entity root = Panda::Instances::instanceRoot(primary);
            if (!root.isValid()) { root = Panda::Instances::additionOf(primary).instance; }
            if (!root.isValid()) { return false; }
            run(root.getId());
            return true;
        });
    };
    addForInstance("instance.revert", "Revert Instance", [this](Panda::UUID instance) {
        m_entityActions->revertInstance(instance, {});
    });
    addForInstance("instance.apply", "Apply Instance to Its World", [this](Panda::UUID instance) {
        m_entityActions->applyInstance(instance, {}, /*forced*/ false);
    });
    addForInstance("instance.applyForced", "Apply Instance to Its World, Forced", [this](Panda::UUID instance) {
        m_entityActions->applyInstance(instance, {}, /*forced*/ true);
    });
    // The worlds selected in the Content Browser, as instances in the world on screen.
    addCommand("world.place", "World", "Place Selected Worlds", [this] {
        Panda::AssetHandlerEditor *handler = Panda::AssetHandlerEditor::current();
        std::vector<Panda::AssetId> worlds;
        for (Panda::AssetId asset : selection().assets()) {
            if (handler != nullptr && handler->getInfo(asset).type == Panda::AssetType::WORLD) {
                worlds.push_back(asset);
            }
        }
        if (worlds.empty() || m_panelsWorld == nullptr) { return false; }
        m_entityActions->placeWorlds(worlds);
        return true;
    });
}

// The tools of the gizmo: the keys the viewport has always had, now with any panel in focus.
void EditorController::registerToolCommands() {
    static const std::pair<const char *, const char *> TOOLS[] = {
        {"gizmo.move", "Move Tool"},
        {"gizmo.rotate", "Rotate Tool"},
        {"gizmo.scale", "Scale Tool"},
    };
    for (int mode = 0; mode < 3; ++mode) {
        addCommand(TOOLS[mode].first, "Tools", TOOLS[mode].second, [this, mode] {
            if (!m_viewportView) { return false; }
            m_viewportView->setGizmoMode(mode);
            return true;
        });
    }
}

void EditorController::registerPlayCommands() {
    addAction("world.play", "World", "Play", [this] { toolbarDidTapPlay(); });
    addAction("world.playWorld", "World", "Play This World", [this] { toolbarDidPickPlay(false); });
    addAction("world.playStartWorld", "World", "Play from Start World", [this] { toolbarDidPickPlay(true); });
    addAction("world.stop", "World", "Stop", [this] { toolbarDidTapStop(); });
}

void EditorController::registerPanelCommands() {
    static const std::pair<const char *, const char *> PANELS[] = {
        {"hierarchy", "Hierarchy"},
        {"inspector", "Inspector"},
        {"contentBrowser", "Content Browser"},
        {"output", "Output"},
        {"build", "Build"},
        {"statistics", "Statistics"},
        {"profiler", "Profiler"},
    };
    for (const auto &[id, title] : PANELS) {
        const std::string panel = id;
        addCommand("panel." + panel, "Window", std::string("Show ") + title, [this, panel] {
            return showPanel(panel);
        });
    }
}

// The focus is where the world is shown: the Scene surface or the Hierarchy. With the focus
// elsewhere (the Content Browser, the inspector, a settings page) or nowhere, the keys of the
// entity commands mean something else or nothing: Backspace there must not delete what is
// selected in the world.
bool EditorController::worldHasKeyboard() const {
    const Context *context = m_root ? m_root->getContext() : nullptr;
    const View *focused = context ? context->getFocusedView() : nullptr;
    if (focused == nullptr) { return false; }
    if (m_viewportView && m_viewportView->sceneHasFocus()) { return true; }
    for (const View *view = focused; view != nullptr; view = view->getSuperview()) {
        if (view == m_hierarchyView.get()) { return true; }
    }
    return false;
}

// The command palette: every command of the editor by name with the keys that run it, and the
// lists of the menu bar (File → New, the recent projects). Enter or a click runs.
void EditorController::showCommandPalette() {
    Context *context = m_root ? m_root->getContext() : nullptr;
    if (context == nullptr) { return; }
    std::vector<PickerItem> items;
    // What choosing a row does, by the index of the row.
    auto actions = std::make_shared<std::vector<std::function<void()>>>();
    for (const Commands::Command &command : m_commands.all()) {
        if (command.id == "palette.show") { continue; }
        items.push_back({command.label, command.group, {}, m_commands.keys(command.id)});
        const std::string id = command.id;
        actions->push_back([this, id] {
            if (!m_commands.run(id)) { LOG_INFO_EDITOR("The command does not apply now: nothing to act on"); }
        });
    }
    {
        for (const Panda::MenuCommandInfo &command : m_app.menuBar().dynamicItems()) {
            items.push_back({command.title, command.menu, {}, {}});
            const uint32_t id = command.id;
            actions->push_back([this, id] { m_app.menuBar().run(id); });
        }
    }
    showPalette(context, "Run a command…", std::move(items), [actions](int index) {
        if (index >= 0 && index < static_cast<int>(actions->size())) { (*actions)[static_cast<size_t>(index)](); }
    });
}

// Go to (⌘P): every entity of the world the panels show and every asset of the project by
// name. An entity becomes the selection, an asset opens in its document and is shown where it lives.
void EditorController::showGoTo() {
    Context *context = m_root ? m_root->getContext() : nullptr;
    if (context == nullptr) { return; }
    std::vector<PickerItem> items;
    auto actions = std::make_shared<std::vector<std::function<void()>>>();
    if (m_panelsWorld) {
        std::vector<Panda::Entity> entities;
        m_panelsWorld->getAllEntitiesWith<Panda::IdComponent>().each([&](Panda::IdComponent &id) {
            Panda::Entity entity = m_panelsWorld->getById(id.id);
            if (entity.isValid()) { entities.push_back(entity); }
        });
        std::sort(entities.begin(), entities.end(), [](Panda::Entity &a, Panda::Entity &b) {
            return a.getName() < b.getName();
        });
        for (Panda::Entity entity : entities) {
            Panda::Entity parent = entity.getParent();
            items.push_back(
                {entity.getName(), parent.isValid() ? "in " + parent.getName() : "entity", entityIconName(entity), {}}
            );
            const Panda::UUID id = entity.getId();
            actions->push_back([this, id] { selectEntity(id); });
        }
    }
    std::vector<uint32_t> assetIds;
    std::vector<PickerItem> assetItems = projectAssetItems(assetIds);
    for (size_t index = 0; index < assetItems.size(); index++) {
        items.push_back(std::move(assetItems[index]));
        const Panda::AssetId id = Panda::AssetId(assetIds[index]);
        actions->push_back([this, id] { openAsset(id); });
    }
    showPalette(context, "Go to an asset or an entity…", std::move(items), [actions](int index) {
        if (index >= 0 && index < static_cast<int>(actions->size())) { (*actions)[static_cast<size_t>(index)](); }
    });
}

// The tab the keyboard is in closes — the selected tab of the dock that has the focus, or of
// the center when nothing has it — the way its close button closes it. The second window (the
// Settings, the Export), while it has the keyboard, is what closes.
bool EditorController::closeFocusedTab() {
    if (m_settings->isFocused()) {
        m_settings->requestClose();
        return true;
    }
    if (m_export->isFocused()) {
        m_export->requestClose();
        return true;
    }
    if (!m_dockManager) { return false; }
    Context *context = m_root ? m_root->getContext() : nullptr;
    View *focused = context ? context->getFocusedView() : nullptr;
    Dock dock = Dock::Center;
    if (focused != nullptr) { m_dockManager->dockContaining(focused, dock); }
    const std::string id = m_dockManager->selectedPanelId(dock);
    return !id.empty() && m_dockManager->closePanel(id);
}

bool EditorController::maximizeFocusedDock() {
    Context *context = m_root ? m_root->getContext() : nullptr;
    View *focused = context ? context->getFocusedView() : nullptr;
    if (!focused) { return false; }
    if (context->focusedTextInput() != nullptr) { return false; }
    Dock dock;
    if (!m_dockManager->dockContaining(focused, dock)) { return false; }
    m_dockManager->maximize(dock);
    return true;
}

} // namespace Editor
