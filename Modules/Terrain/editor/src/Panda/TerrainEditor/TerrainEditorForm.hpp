#pragma once

#include "Panda/TerrainEditor/TerrainTool.hpp" // Panda::TerrainBrushSettings

#include <PandaEditorKit/EditorExtensions.hpp> // Editor::AssetEditor, AssetEditorContext

#include <Panda/Assets/Base/Asset.hpp>
#include <PandaUI/PandaUI.hpp>

#include <cstdint>
#include <functional>
#include <string>

namespace TerrainEditor {

// The pages of the form of a terrain (FormWidgets.hpp, the pages of a form). The first one
// lists the parts of the file; a part is entered, and a list of layers leads into a layer.
enum class TerrainPage {
    Root,       // the parts: Relief, Ground, Grass & Bushes, Trees
    Relief,     // the grid of heights: its size, Resize, Import Heightmap, the sculpt brush
    Ground,     // the four layers of the ground: the paint brush
    Grass,      // the list of the layers of grass and bushes
    GrassLayer, // a layer of it: what grows, where, how it looks from afar, its brush
    Trees,      // the list of the layers of trees
    TreeLayer,  // a layer of it: what a tree is, its trees, its brush
};

// Where the form is — survives its rebuilds (lives in the tab's TerrainAssetEditor).
struct TerrainEditorState {
    Panda::AssetId assetId = 0; // whose state this is: the form was rebound to another asset — reset
    TerrainPage page = TerrainPage::Root;
    uint32_t grassLayer = 0; // GrassLayer::id of the page GrassLayer
    uint32_t treeLayer = 0;  // TreeLayer::id of the page TreeLayer
};

// The editor brush: one instance per process, registered as a viewport tool when the
// editor part is loaded (TerrainEditorExtensions.cpp); the forms edit its settings.
Panda::TerrainTool &terrainTool();

// Everything the form needs from the host tab.
struct TerrainFormHost {
    Panda::TerrainTool *tool = nullptr; // the editor's canonical brush state; edits — settingsChanged()
    TerrainEditorState *state = nullptr;
    // Rebuild the form at the start of the next tick: the set of rows depends on the values and
    // on the page, and the form must not be torn down from a callback of its own control.
    std::function<void()> rebuild;
};

// The form of a terrain: the page of the state. Every page edits its part of the .terrain file
// and nothing else; what a terrain looks like in a world — its material, its physics — is of
// the world (the Terrain component), and how far it is drawn is of the project (Settings).
//
// A brush lives on the page of what it edits — Relief, Ground, a layer of grass placed by the
// brush or by points, a layer of trees — and its first row is its switch: "Off", or a mode of
// it. It works while its page is shown: leaving the page, Stop of the banner of the Scene and
// closing the tab put it down. One-off operations with parameters (Resize, Import Heightmap,
// Add Layer, Scatter) are modal dialogs (TerrainDialogs): the form has a button for them.
void buildTerrainEditor(PandaUI::View &container, Panda::AssetId id, const TerrainFormHost &host);

// Tab form of a .terrain asset (the AssetKindUi::createEditor registry): one instance per tab,
// the page of the form survives rebuilds.
class TerrainAssetEditor final : public Editor::AssetEditor {
public:
    explicit TerrainAssetEditor(const Editor::AssetEditorContext &context);
    void build(PandaUI::View &container) override;
    std::string page() const override;

private:
    Editor::AssetEditorContext m_context;
    TerrainEditorState m_state;
};

} // namespace TerrainEditor
