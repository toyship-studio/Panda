#pragma once

#include <PandaEditorKit/Widgets/EditorView.hpp>
#include "UI/CreateAction.hpp"
#include "UI/Widgets/PanelHeader.hpp"

#include <Panda/Base/UUID.hpp>

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace Panda {
class World;
} // namespace Panda

namespace Editor {

// Intents of the hierarchy panel — implemented by Editor::EntityActions. The identity
// of entities is the engine UUID (0 = the root: the world itself). No reactive machinery: explicit
// named calls.
enum class PrimitiveKind { Cube, Sphere, Capsule, Plane, Cylinder };

class HierarchyPanelOutput {
public:
    virtual ~HierarchyPanelOutput() = default;
    virtual void hierarchyDidSelectEntities(const std::vector<Panda::UUID> &entityIds) = 0; // empty = clear selection
    // What can be created under the entity (0 = at the root of the world): the same list as in
    // File → New.
    virtual CreateActions hierarchyCreateActions(Panda::UUID parentId) = 0;
    virtual void hierarchyDidRequestDuplicate(const std::vector<Panda::UUID> &entityIds) = 0;
    virtual void hierarchyDidRequestRename(Panda::UUID entityId) = 0; // asks the new name and sets it
    virtual void hierarchyDidActivateEntity(Panda::UUID entityId) = 0; // a double click: the camera goes to it
    // The clipboard of entities is text — a fragment of a world file: Copy writes the entities
    // with everything under them, Paste adds what the clipboard holds as new roots.
    virtual void hierarchyDidRequestCopy(const std::vector<Panda::UUID> &entityIds) = 0;
    virtual void hierarchyDidRequestPaste() = 0;
    virtual void hierarchyDidRequestDelete(const std::vector<Panda::UUID> &entityIds) = 0;
    virtual void hierarchyDidReparent(const std::vector<Panda::UUID> &itemIds, Panda::UUID newParentId) = 0; // 0 = to root
    // Worlds placed in worlds (context/instances.md): the entity with everything under it becomes
    // a world and an instance of it; the instances the entities are parts of become plain
    // entities; the world an entity is a part of an instance of opens in its tab.
    virtual void hierarchyDidRequestSaveAsWorld(Panda::UUID entityId) = 0;
    virtual void hierarchyDidRequestUnpack(const std::vector<Panda::UUID> &entityIds) = 0;
    virtual void hierarchyDidRequestOpenWorld(Panda::UUID entityId) = 0;
};

// What the tree shows of a world besides the world itself: the open branches, where it is
// scrolled, what it searches. The tab of a world keeps it while another world is in front.
struct HierarchyState {
    std::vector<Panda::UUID> expanded;
    float scroll = 0.f;
    std::string search;
};

// VIEW: the hierarchy panel — the left column of a world tab. The tree is read directly from the
// engine World (TreeItem = UUID), and intents are sent outward through HierarchyPanelOutput.
// Contains no model mutations.
class HierarchyPanelView final : public EditorView {
public:
    explicit HierarchyPanelView(HierarchyPanelOutput *output);

    HierarchyState captureState() const;
    void restoreState(const HierarchyState &state); // an empty state: the roots, nothing open

    // Input.
    void setWorld(Panda::World *world); // tree source; reload() after structural changes
    void reload();                      // re-read the tree (recomputes the root entities)
    void setRootTitle(std::string title); // root name = the name of the open world file
    // A world is one tree: the Hierarchy shows its root entity and what is under it, and
    // nothing else. 0 — every entity without a parent (the game plays).
    void setRootEntity(Panda::UUID entity);
    void setSelectedEntities(const std::vector<Panda::UUID> &entityIds); // programmatic highlight of the selection
    void expandEntity(Panda::UUID entityId, bool expanded);
    // The entities without a parent open: the tree of a game in a world the tab did not show
    // starts the way the tab of that world does, with the root of the world open.
    void openRoots();
    // The entity comes into view: its ancestors are expanded and the tree scrolls to its row when
    // it is outside the window (an entity picked in the viewport is found in the hierarchy).
    void revealEntity(Panda::UUID entityId);
    void flashEntity(Panda::UUID entityId); // reveal + a blink of the row, the selection stays
    // The search field takes the keyboard (the Find command of the editor).
    void focusSearch();

private:
    void addSubviews() override;
    void setupLayout() override;
    void setupStyle() override;

    bool pointerDown(PandaUI::PointerEvent &event) override; // click on the background → clear the selection
    bool keyDown(PandaUI::KeyEvent &event) override;         // Escape leaves the search; the rest goes to the commands

    void configureTree();
    void showContextMenu(PandaUI::TreeView &tree, Panda::UUID entityId, PandaUI::Point position);

    HierarchyPanelOutput *m_output;
    Panda::World *m_world = nullptr;
    std::string m_rootTitle = "World";
    Panda::UUID m_rootEntity = 0; // the root of the world; 0 — the synthetic top (in Play)
    // The rows under the root of the tree, recomputed in reload(): the root entities, or — while
    // the search has text — every entity whose name has it, as a flat list by name.
    std::vector<std::uint32_t> m_rootChildren;
    // The children of the entities the tree asked about, in the order of the world; cleared by reload.
    std::unordered_map<std::uint32_t, std::vector<std::uint32_t>> m_children;
    const std::vector<std::uint32_t> &childrenOf(std::uint32_t uuid);
    std::string m_search; // lowercase; empty — the tree as it is
    std::shared_ptr<PandaUI::TextField> m_searchField;
    std::shared_ptr<PandaUI::TreeView> m_tree;
    std::shared_ptr<PandaUI::Label> m_empty; // "No world is open", in place of the tree
};

} // namespace Editor
