# Modules and plugins

How the engine is divided into modules and how the editor is extended. Code: `Panda/Extensions`,
`Panda/Packages`, `PandaEditorKit`, `cmake/modules.cmake`, `PandaEditor/src/Project/Modules`, `PandaEditor/src/Project/Plugins`. For the authors:
`PandaSDK/docs/modules/`, `PandaSDK/docs/plugins/`.

- A **module** (`module.json`) is a large system of the engine: terrain, physics. It is C++ against the
  engine, written by its team, linked statically and switched on per project. It exists for clean
  boundaries and fast builds, not for code of strangers.
- A **plugin** (`plugin.json`) extends the editor for its user and is data only: themes and icons.
- **The code of a game is neither.** It is Bamboo, so Bamboo has to cover every need of a game.

## Decisions

- **Registries, not an event bus.** A contribution goes into a list its host owns:
  `GameContext::getExtensions()` for the engine, `editorExtensions()` for the editor.
- **The core uses the same registries.** It includes no module and knows none by name.
- **User data survives a missing module.** A component or a section nobody registered is kept as JSON and
  written back (`ForeignValue`), with a warning. The binary files of a game hold registered data only.
- **Modules belong to a project, plugins to a user.** The truth is `disabledModules` of the project;
  exactly that set is registered in the game. Contributions are never taken out, so another set needs a
  restart of the editor, and the settings offer it.
- **Every game has the code of every module.** The engine of a game is prebuilt, so no build has to know
  the modules of a project and none compiles a part of the engine. A module that is off is not
  registered: it takes the place of its code in the file and nothing while the game runs.
- **No dynamic loading of modules.** It would only serve code of strangers in a prebuilt editor.
- Ids are reverse domains; the engine has `dev.pandaengine.<name>`.
- One toolchain per platform, since script bundles load into the prebuilt editor: MSVC, Apple Clang, and
  GCC or Clang with libstdc++.
- No store before there is content. The registry starts with plugins, because data is cheap.

## How modules get into a host

- `cmake/modules.cmake` finds every folder of `Modules/` with a manifest and orders them by their
  dependencies. `PANDA_MODULE_<FOLDER>=OFF` leaves one out, `PANDA_MODULES=OFF` all of them; CI builds
  that too.
- The entry points are in one table the build of the engine generates (`builtinModules()`), and are called
  before the first world: in the editor those the project has on, in a game those its data names
  (`RuntimeManifest::modules`).
- The resources of a module lie in the SDK, and the cook takes those of the modules that are on.
- The parts for the engine are registered when a project opens, the parts for the editor once its
  controller exists. A contribution that comes late is taken in all the same: its resources are made and
  the worlds alive get its pools.
- A module is on only with its dependencies (`ProjectModules::resolve`).

## The registries of the engine

| Registry | What it takes |
|---|---|
| `components` | a type: its key in the file, its text, its references to entities, its copies, the main one of its kind |
| `assetKinds` | a kind of file: how it is loaded and saved, what it names (`encodeReferences`) |
| `worldSystems` | the phases of a frame, the order by names, drawing, occluders, the life of a running world |
| `appSystems` | a service of the application, such as the mixer of sound |
| `settings` | a section of the project or of the editor |
| `resourceProviders`, `shaderTemplates`, `sceneShaders`, `meshLayouts` | static assets, shaders and vertex layouts |
| `scriptHostApis` | a table of C functions for scripts, found by its name and version |

- A system keeps its state in `World::context<T>` and erases it at stop.
- **A built-in asset has a named id that never changes its meaning** (`BuiltinAsset`, constants of a
  module from `0xE0000000`). Numbers by the order of creation once broke the materials of projects.

## The registries of the editor

- An editor part knows `PandaEditorKit` and the engine, not the editor. The Kit depends on Panda and
  PandaUI.
- The registries: `componentInspectors`, `assetKinds`, `assetCreators`, `documentTypes`,
  `settingsSections`, `statistics`, `viewportTools`, `viewportOverlays`, `materialPreviews`,
  `iconFolders`. What the editor does for a part is `EditorHost`.
- **How a form behaves is decided once, in the rows of the Kit.** Each names the field it edits. From
  that come the mixed state of a selection, the marks of an instance, one step of undo per gesture, and
  Copy Values.
- A choice is one palette everywhere (`showPicker`), a reference one field: a click shows where the thing
  is, a double click selects it, a drop sets it.
- An icon of an entity is that of its first component that says what it is (`characteristic`).

## Plugins

- **A kind of data is accepted when the editor can load and unload it live and nothing in it runs.**
  Themes and icons are; texts for a translation come after `tr()` across the editor.
- Not plugins: code of any kind, keyboard layouts, templates of projects, packs of assets.
- `EditorPlugins` scans the built-in ones and `<userdata>/Panda/Plugins/<id>`. The store installs from the
  registry: `infrastructure.md`, "Plugins in the editor".
- The theme in use is a setting of the editor, applied before the panels are built.

## Open items

- **Vegetation out of the core**: the crown and grass shaders become files of a project, not a module; the
  bake of an impostor stays a mechanism (`handover.md`, "Vegetation belongs to a project").
- Translation of the editor.
- Building modules and exporting a game on Windows is checked by CI only.
- Once packages are published, the registries, the contributions and `EditorHost` are a contract: keep
  them narrow, prefer data, break them in major versions only.

## Rejected

- Components by reflection, with the inspector, the file and the script API generated. The mapper is where
  ids become references and old fields are read; a form made by hand is better, at about 70 lines.
- A global event bus.
- A C ABI for modules: it cannot cover entities, rendering and physics.
- Binary C++ packages, modules as sources copied into a project, a stable ABI for plugins.
- A library per module, for a game to link only its own: each build system would have to read the choice of
  the project, and a package of Swift cannot.
- Gameplay in C++ modules next to scripts: two bases of code in one game.
- Scripts that link the engine in place of the flat ABI. The ABI is what makes the reload safe, keeps the
  SDK small, and lets a game be written in other languages.
