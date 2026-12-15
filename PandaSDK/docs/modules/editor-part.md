# The editor part

The editor part is what the module shows in the editor: inspector sections of its components,
the look and the form of its asset kinds, tools and overlays in the viewport, settings
sections, statistics. It is built on `PandaEditorKit` — the editor layer for editor parts —
and knows only the Kit and the engine, never the editor's own sources. The Kit gives form
widgets, undo commands, the registries of contributions and a host interface for everything
the editor keeps to itself (the document stacks, the asset picker, the viewport session).

## The entry point

```cpp
// editor/include/Panda/ParticlesEditor/ParticlesEditorExtensions.hpp
namespace Editor { class EditorExtensions; }
namespace ParticlesEditor {
    void registerExtensions(Editor::EditorExtensions &extensions);
}

// editor/src/Panda/ParticlesEditor/ParticlesEditorEntry.cpp
#include <PandaEditorKit/EditorPackageEntry.hpp>
PANDA_PACKAGE_EDITOR_ENTRY(ParticlesEditor::registerExtensions)
```

The editor calls it through its generated table when a project that enables the module is
opened, once per process, after the editor coordinator exists (`editorHost()` is valid from
the first line). After the parts are loaded the editor picks up the new icon folders and
rebuilds the settings and statistics sections; nothing is ever unregistered.

## The registries

`Editor::EditorExtensions` (`editorExtensions()`):

| Registry | Contribution |
|---|---|
| `componentInspectors` | `ComponentInspector {component, displayName, icon, characteristic, setPresence, build}`: the inspector section of a component type (by its registry key) and its Add Component entry |
| `assetKinds` | `AssetKindUi {kind, icon, color, createEditor, dock}`: the icon and the color of an asset kind in the Content Browser and on tabs, the form of its tab (`AssetEditor`) and the dock the tab opens in (the center unless said) |
| `assetCreators` | `AssetCreator {title, create(directory) → path}`: an asset the editor can create: an entry of File → New and of the Content Browser menu. `title` is the noun ("Terrain"), the menu says "New"; the core registers and selects the new file |
| `viewportTools` | `ViewportTool` (an owned object): runs before the world update in EDIT, may capture the left mouse button, draws helper lines |
| `viewportOverlays` | `ViewportOverlay {name, appendHelperLines(world, lines, viewProj, frame)}`: helper lines over the world the World view shows, in EDIT and PLAY |
| `settingsSections` | `SettingsSection {scope, title, build(section, store)}`: the form of a settings section ([Settings](settings.md)) |
| `documentTypes` | `DocumentType {id, title, icon, create, dock}`: a document the "+" of a dock (in that dock) and the Window menu (in the dock of the type, the center unless said) open, one instance at a time |
| `statistics` | `StatisticsSection {title, rows, collect(values)}`: a section of the Statistics panel, polled once a frame |
| `materialPreviews` | `MaterialPreview {matches, vertexLayout, packVertices, bindInputs}`: the preview sphere of materials on the module's shaders |
| `iconFolders` | `editor/resources/<folder>` names: PNG icons (white alpha masks, tinted by the UI) added to the shared icon library; the token is the file name |

## An inspector section

```cpp
#include <PandaEditorKit/ComponentCommands.hpp>
#include <PandaEditorKit/EditorExtensions.hpp>
#include <PandaEditorKit/Widgets/FormWidgets.hpp>

using namespace Editor;
using namespace PandaUI;

void buildEmitterSection(CollapsibleSection &section, const ComponentInspectorContext &context) {
    ComponentForm<Panda::ParticleEmitterComponent> form(context);
    auto data = form.data;   // a copy of the component of the primary target: the rows change it
    auto emit = form.commit; // writes the copy to every target that has the component, as one undoable edit

    addToggleRow(section, "Playing", data->playing, [data, emit](bool v) { data->playing = v; emit(); }, "playing");
    addNumberRow(section, "Rate (1/s)", 0.f, 5000.f, data->rate, [data, emit](float v) { data->rate = v; emit(); }, "rate");
    addColorRow(section, "Start Color", data->startColor, [data, emit](const Panda::Color &c) { data->startColor = c; emit(); },
                "startColor");
    addAssetRow(section, "Material", "material", static_cast<uint32_t>(data->material.getId()), [data, emit](uint32_t id) {
        data->material = assetRefOf(id);
        emit();
    }, "material");
}

void ParticlesEditor::registerExtensions(EditorExtensions &extensions) {
    ComponentInspector emitter;
    emitter.component = "particleEmitterComponent"; // the registry key: presence on an entity is checked by it
    emitter.displayName = "Particle Emitter";        // the Add Component item; the section title in caps
    emitter.icon = Ic::Sprite;                       // the icon of an entity with the component (Hierarchy, tabs)
    emitter.setPresence = setComponentPresence<Panda::ParticleEmitterComponent>; // add / remove, one undo step each
    emitter.build = buildEmitterSection;
    extensions.componentInspectors.add(std::move(emitter));
}
```

The pattern (`PandaEditorKit/ComponentForm.hpp`): the section edits a copy of the component
and commits it as a whole on every change. `ComponentForm<T>::commit` is `commitComponent<T>`:
it writes the copy to every target that has `T` with one undo
command (`GenericComponentUpdate<T>`: consecutive edits of the same targets merge, so a drag
is one undo step); `setComponentPresence<T>` adds or removes it with one command
(`AddRemoveComponentCommand<T>`). The sections of the core — the camera, the lights, the
meshes — are entries of the same registry (`CoreComponentInspectors.cpp` of the editor is a
longer example of the same pattern).

An entity shows the icon of its most telling component: a component that says what the entity
is keeps `characteristic = true` (the default) and gives its icon first; set it to `false` for
a component many kinds of entities carry, as the core does for its meshes and the sprite.

**Every row names the field it edits** — the last argument of each `add…Row`, the key of the
field in the file (the component object your encoder writes), a path for a nested one:
`"radius"`, `"camera/fieldOfView"`, `"gravity/1"` for the second item of a list. That is all a
section does for what the form shows of the field; the form of the entity finds the rest from
the text of the component (`ComponentFields`), for every section alike:

- **several targets** — the field differs among them: the row says so and its editor shows "—"
  in place of the primary value (per axis in a vector row);
- **an instance of a placed world** — the field is the instance's own: the row takes the
  accent color and a bar, and its right-click menu offers Revert, Apply to the placed world and
  Apply Forced.

```cpp
addNumberRow(section, "Radius", 0.001f, 1000.f, data->radius, [data, emit](float v) { data->radius = v; emit(); }, "radius");
addVector3Row(section, "Offset", data->offset, [data, emit](glm::vec3 v) { data->offset = v; emit(); }, "offset");
addEntityRow(section, "Connected", context.world, data->connectedEntity,
             [data, emit](Panda::UUID id) { data->connectedEntity = id; emit(); }, "connectedEntity");
```

A row that names a field the component does not have is told once in the log of the editor
when the form first shows it. A row of a form that is not of a component — the settings, an
asset tab — names none. A row made by hand (`std::make_shared<PropertyRow>`) gets its field
with `setField`.

The rows: `addNumberRow`, `addToggleRow`, `addColorRow`, `addComboRow`, `addVector3Row`
(X/Y/Z, mixed per axis), `addEntityRow` (`EntityWell`: a drop from the Hierarchy, a click
clears), `addAssetRow` (`AssetWell`: a drop, the picker, the thumbnail, a click selects the
asset; a double click opens it). Each returns its `PropertyRow`. A row whose field has a least
width — a well — puts the field under its label in a form too narrow for both in a line.
`makeFormSection`, `makeFormButton`,
`makeFormButtonRow`, `makeFormHint` build the rest; `Typography.hpp` has the font tokens,
`Icons.hpp` the core icon tokens. A section is rebuilt when the targets change or the data is
changed outside the form (undo), so it holds no state.

An edit of a running world: `commitComponent` writes the component values, nothing more. A
system that keeps runtime state derived from them is told by the section (the Physics
inspector calls `propertiesUpdated` of the simulations found in the world context after the
commit). The editor part may include the engine part's headers — it is the same module.

## An asset kind in the editor

```cpp
std::unique_ptr<AssetEditor> createEditor(const AssetEditorContext &context) {
    return std::make_unique<TerrainAssetEditor>(context);
}

extensions.assetKinds.add({"terrain", Ic::Terrain, Color(0x86A65BFF), createEditor, Dock::Right});
extensions.assetCreators.push_back({"Terrain", createTerrain}); // writes a flat terrain, returns the path
```

An `AssetEditor` is one object per open tab; `build(container)` fills the tab form and is
called again after an undo, a reload or `context.rebuild()`, so the object keeps what must
survive a rebuild (the page of the form, the layer it shows). `AssetEditorContext` carries the
asset id and `rebuild` (rebuild at the next tick — never tear the form down from its own control).

**The dock.** Every kind of window of the editor names the dock it opens in
(`Editor::Dock`, `PandaEditorKit/Dock.hpp`: `Left`, `Right`, `Bottom`, `Center`); the tab of an
asset — by `AssetKindUi::dock`, the center unless the kind says otherwise. A kind whose form is
used with the world in sight names `Dock::Right`: the form of a terrain stands next to the Scene
its brushes work in. A tab that is open comes forward where it stands, and the layout keeps the
place of every open tab.

**A form in pages.** A form with much in it is not one long column: it is pages one enters
(`PandaEditorKit/Widgets/FormWidgets.hpp`). `FormPageRow` is a row that leads to a page — an
icon, a title, a caption that says what is there, a place for a control of its own before the
arrow (the switch of a layer); `makeFormPath` is the way back over a page — the pages above it
as links and its own title. The page is state of the `AssetEditor` object; `page()` names the
page the last `build` made, so that the tab shows another page from its top and the same page
where it was scrolled to:

```cpp
void TerrainAssetEditor::build(PandaUI::View &container) {
    // … the path, then the rows or the sections of m_state.page
    container.addSubview(std::make_shared<FormPageRow>(Ic::FloraTree, "Trees", "14 layers", [this] {
        m_state.page = TerrainPage::Trees;
        m_context.rebuild();
    }));
}
std::string TerrainAssetEditor::page() const { return "trees"; } // by m_state
```

Edits of the asset are commands on the document's stack:

```cpp
Panda::CommandHistory &stack = editorHost().assetUndoStack(assetId);
stack.execute(command); // applies the command and marks the document unsaved
```

`record(command)` instead of `execute` puts a change that is already applied on the stack — a
stroke of a brush that painted while the pointer moved: the command is there to be undone.

A command is a `Panda::WorldCommand` with `execute`, `undo`, and `canMerge` / `merge` / `seal`
for continuous gestures (a number typed character by character is one step). An operation
that recreates the data as a whole (a resize, an import) is not a command: it calls
`editorHost().clearAssetUndoStack(id)`, as a reload does, and `refreshAssetEditors(id)` so the
open forms reread the document. The Save of the tab goes through the kind's `save`
([Asset kinds](asset-kinds.md)). A one-off operation with parameters is a modal
`PandaUI::Dialog` that collects the input and calls back; the form applies the result.

## The viewport

A `ViewportTool` is an object the registry owns:

```cpp
class TerrainTool final : public Editor::ViewportTool {
    void update(const Editor::ViewportToolFrame &frame) override; // every frame in EDIT, before the world update
    bool isDriving() const override;                              // the tool holds the LMB: rect-select and the gizmo are off
    void appendHelperLines(std::vector<HelperLine> &lines, const glm::mat4 &viewProj, PandaUI::Rect viewportFrame) const override;
};
s_tool = static_cast<TerrainTool *>(&extensions.viewportTools.add(std::make_unique<TerrainTool>()));
```

`ViewportToolFrame` gives the world being edited, the viewport camera, the matrices, the
camera position, the pointer over the surface of the World view (`viewportHovered`, `pointerPosition` in
viewport points, `pointerDown` — the left button went down over the surface and is held) and
the frame time. A tool reads no `Panda::Input`: that is the game's. A tool that edits an
asset runs an editing session: `editorHost().beginViewportEditing(title, assetId, onStop)`
shows the border and the banner with Stop (the title says what the left button does:
"Sculpting — land.terrain"), routes Undo and Save from the viewport to that document
and calls `onStop` when the user stops or closes the tab; the tool releases itself and calls
`endViewportEditing`. A stroke is one command on the document's stack. The form takes the tool
up and puts it down where it shows what the tool edits (the terrain: the row "Use in Scene" of
the BRUSH section of a page).

A `ViewportOverlay` draws without input: `appendHelperLines(world, lines, viewProj, frame)` is
called once a frame while the World view renders (EDIT, and PLAY looked at through it),
over the world it shows, with the editor camera. `HelperLine` is a segment in window coordinates — the overlay projects its world
geometry itself and appends the lines in the order of importance, nearest first: the
viewport draws as many as its share of the draw list holds. An overlay reads its own setting
(the Physics module: `showColliders` of the editor scope) and appends nothing when it is off.

## Settings, documents, statistics, previews

- `settingsSections` — the form of a section over the store of its scope ([Settings](settings.md)).
- `documentTypes` — a `Document` (`PandaEditorKit/Document.hpp`: title, icon, view, dirty, save,
  revert, undo stack, refresh) the dock's "+" menu offers; one open instance per type,
  restored with the layout. `DocumentType::dock` is where a command opens it; the "+" of a dock
  opens it in that dock.
- `statistics` — `{"FLORA", {"Blocks", "Plants", "Rebuilds"}, collect}`: `collect(values)` fills
  one number per row once a frame.
- `materialPreviews` — how the preview sphere draws a material on the module's shaders:
  `matches(material)` picks the rule (by the shader id or by a field convention),
  `vertexLayout` + `packVertices` repack the sphere for a custom layout, `bindInputs` binds
  placeholder inputs (a splatmap) before the draw.

## The host

`Editor::editorHost()` is the editor seen from a part — one interface, implemented by the
editor coordinator:

| | |
|---|---|
| assets | `assetTitle(id)`, `selectAsset(id)` (its tab opens), `assetThumbnail(id)`, `pickAsset(context, at, kind, onPick)`, `openFileDialog()` |
| documents | `assetUndoStack(id)`, `clearAssetUndoStack(id)`, `refreshAssetEditors(id)`, `refreshFromWorld()` (the data was recreated structurally: the panels reread the world) |
| viewport | `beginViewportEditing(title, document, onStop)`, `endViewportEditing()` |
| settings | `settings(scope)`, `commitSettings(scope, command)`, `openSettings(scope, section)` |

What is selected is `Editor::selection()` (`PandaEditorKit/Selection.hpp`): the entities of the
world the editor shows (`entityIds()`, `entities()`, `isSelected(id)`) or the assets of the
project (`assets()`), one or the other. An overlay asks it while it draws (the Physics module
outlines the collider of a selected entity in full); `version()` counts the changes for a part
that keeps something per selection. A part selects through the host (`selectEntity`,
`selectAsset`): the panels and the tabs follow at once.

A line for the Output panel is `LOG_INFO_EDITOR` / `LOG_WARN_EDITOR` / `LOG_ERROR_EDITOR`
(`Foundation/Logger.hpp`): the panel shows that channel and nothing else.

Everything else — the world, the entities, the assets, the registries — the part takes from
the engine directly.

## Rules

- No editor sources: `PandaEditorKit`, `PandaUI`, `Panda` and the module's engine part are
  the whole include path. If the part needs something the Kit does not have, extend the Kit
  (a registry, a widget, a host method) so that every module can use it.
- No global editor state in the part beyond what the registry owns (a tool) or a static
  that lives with the process.
- Forms hold no state; what must survive a rebuild lives in the `AssetEditor` object or in
  the tool.
- Every edit of user data is a command on the right stack: the world's (components,
  entities), the document's (an asset), the settings scope's (`commitSettings`).
