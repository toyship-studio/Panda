#pragma once

namespace Editor {
class EditorExtensions;
}

namespace TerrainEditor {

// Contributions of the editor part of the Terrain module to the editor registries (PandaEditorKit,
// context/plugins.md, stage 2): the inspector section of the terrain component, the tab form of a
// .terrain asset, the viewport brush, the Settings sections (TERRAIN, FLORA), the "New Terrain" item,
// the flora statistics section, icons. Entry point — TerrainEditorEntry.cpp
// (PANDA_PACKAGE_EDITOR_ENTRY).
void registerExtensions(Editor::EditorExtensions &extensions);

} // namespace TerrainEditor
