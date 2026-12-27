# Panda architecture

Panda is a set of libraries with strict boundaries; the main rule is that the runtime, the SDK and
the editor never mix roles. This document covers the libraries and their dependencies, `World`
(`Panda/include/Panda/GameLogic/World.hpp`), scripting (`Panda/src/Panda/ScriptEngine`, `PandaSDK`)
and background jobs (`PandaAsync`).

## Libraries and boundaries

### Libraries

- `Foundation`: the bottom layer shared by Fern, Miren and Panda — logging, the editor log
  callback and the log history in memory, asserts, the allocator and the memory blob, the profiler, platform and graphics API
  detection, the command buffer, a semaphore, thread names, a file reader, SHA-256. A library and
  a namespace of its own that lives in the folder of the lowest library that needs it,
  `Fern/Foundation`: it has no mirror, and whoever takes Fern alone takes it along.
- `Rain`: serialization (coders for JSON, YAML and binary; JSON values, `Rain::Value`).
- `Fern`: the platform layer: windows, OS events (the input, the focus and the minimizing of a
  window — `WindowFocus` / `WindowLostFocus`, `WindowMinimized` / `WindowRestored`), graphics
  context, native menu, the file watch (`Fern::FileWatcher`, below), the writing of a file whole
  or not at all (`Fern::writeFileAtomically`, below), the lock of a file (`Fern::FileLock`,
  below), a haptic tap (`Fern::playHaptic`: iOS plays
  it, the desktops have no motor in the hand and do nothing), and the network layer `Fern::Net`
  on the stacks of the systems
  (`context/networking.md`); it links PandaAsync for the completions of requests. Every input
  event carries the modifiers of its moment (`Fern::Modifiers`, read from the OS by the
  platform), so no consumer tracks the modifier state: the PandaUI hosts copy it into their
  events. Every press gets its release: a focus loss posts the releases of the keys still held
  (the OS swallows them), on macOS a modifier release the window never saw (Cmd+Shift+4, Cmd+Tab)
  is posted by the next event; `Panda::Input` also drops its buttons and touches on the loss
  (`Input::releaseAll`).
  The system may hold the application in a loop of its own: an open menu, a window dragged by its
  edge. The events wait in the queue meanwhile, all of them (`Foundation::CommandBuffer` grows), and
  are read when the loop of the application goes on. On macOS a request to quit closes an open menu,
  or it would wait as long as the menu does; and every entry of the layer has an autorelease pool of
  its own — there is no `[NSApp run]` to give one, and what is autoreleased without a pool lives for
  ever: a former menu bar goes on answering clicks.
  `Fern::FileWatcher` (`Fern/Files/FileWatcher.hpp`) watches folders with everything under
  them, and single files, and tells which paths changed. The system reports on a thread of its
  own and the changes wait in the watcher until its owner takes them (`take`) on its own
  thread: nothing is called back, a path is told once however often it changed, and what
  happened to it is not said — the owner looks at the path as it is now. The paths are real
  ones (links resolved). When the system loses track, `Changes::everything` says that anything
  watched may have changed. A watched folder is the system's to report (`Fern/src/Files`):
  FSEvents on macOS (`Apple/FileWatcherFSEvents.cpp`: one stream, file-level events gathered
  for 0.1 s), `ReadDirectoryChangesW` on Windows (`Windows/FileWatcherDirectoryChanges.cpp`: a
  handle per watched folder, the folders under it followed by the system, the reads ending on
  one completion port) and inotify on Linux (`Linux/FileWatcherInotify.cpp`: a watch on every
  folder of the tree, kept with the tree as folders are made, moved and removed). A folder
  under a watched one is told like a file — when it is made, removed, moved or renamed, not
  when something changes inside it — and one moved in whole may be told alone: the owner reads
  a folder it is told of. A watched single file is not the system's: a portable scan (a thread
  that compares times and sizes) looks at the few of them four times a second on every
  platform. The same scan reads whole folders once a second where the system's watch would
  not start (Linux: a tree of more folders than the user has inotify watches) and where
  `Backend::Scan` asks for it (a network drive).
  `Fern::writeFileAtomically` (`Fern/Files/AtomicWrite.hpp`) writes the bytes into a new file
  next to the target (`.<name>.<process>-<n>~`: a dot and a tilde, scrap to a watcher), flushes
  it (`fsync`; `FlushFileBuffers` on Windows) and renames it over the target (`rename`;
  `MoveFileExW`, tried again for a second while a scanner of the system holds the new file):
  the old file is never left cut. A link is written through, the permissions of the old file
  stay, a read-only file is refused as a write in place would be. Every file the editor writes
  for the user goes through it (`PandaEditor/src/Project/System/JsonFiles.hpp` for the JSON
  ones).
  `Fern::FileLock` (`Fern/Files/FileLock.hpp`) holds an exclusive lock of a file — `flock` on
  macOS, iOS and Linux, `LockFileEx` on Windows — that the system lets go when the process ends
  in any way, a crash and a kill too, and that no process started from this one inherits
  (`O_CLOEXEC`, a handle without inheritance): what tells a folder whose owner is alive from one
  a dead process left (the backups of the editor). The smoke test `FernFilesSmoke`
  (`scripts/fern_files_run_smoke.*`) checks the write and the lock and runs the system's backend
  of the watch and the scan over a folder of its own; CI runs it on the three systems.
  **An application on iOS** (`Fern/src/Platform/System/IOS_System`) lives by the scenes of UIKit
  (required of everything built with the iOS 27 SDK), and adopts them in code: the app delegate
  answers `configurationForConnectingSceneSession` with `WonderSceneDelegate`, so the Info.plist
  of a game carries no scene manifest. The game starts with its first scene (`startApp`). The
  controller and the view the engine draws into live as long as the process, and every scene
  that connects puts a window around them: UIKit may let a scene of a process in the background
  go and connect one again later. A scene of another role (a display that was plugged in) gets
  no delegate, and the system shows the game there by itself. The screen is the game's, whole:
  the controller hides the status bar (an iPad shows one in landscape too; with it hidden
  iPadOS draws no resize handle in the corner of a game that fills the screen) and defers the
  system gestures of the screen edges to the second swipe. What devices a game is made for and
  how it may be held are files of its Export project (`TARGETED_DEVICE_FAMILY`,
  `UISupportedInterfaceOrientations`): a game built for the iPhone alone runs on an iPad as a
  phone application, in a window the size of a phone. The orientation is not locked
  (`prefersInterfaceOrientationLocked`): the lock holds whatever the screen showed when it was
  taken, and a game started on an iPad held upright would stay small after the turn.
- `Miren`: the renderer abstraction with Metal, Direct3D 11 and OpenGL/GLES backends. The backend
  is fixed at build time by the CMake option `PANDA_SHADER_BACKEND` (`cmake/shader_bake.cmake`):
  Metal is the default on macOS, D3D11 on Windows, OpenGL elsewhere (GLES on mobile targets). The
  SDK build scripts also select Metal for iOS. The option reaches the code as a compile
  definition `Foundation/GraphicsAPI.hpp` reads; Fern built alone names the same choice
  `FERN_GRAPHICS_API` and carries the definition on its target, to Miren and to whoever links it.
- `MirenTools`: shader baking with `slangc` and the vendored SPIRV-Cross (see the shader toolchain
  in `context/rendering.md`).
- `Panda`: the engine core: application loop, world, ECS, assets, script host.
- `PandaAsync`: the background job scheduler (see "Multithreading (PandaAsync)" below).
- `PandaRuntime`: the minimal game runtime, without the editor.
- `PandaEditor`: the editor; its UI is built on PandaUI. Its updater is `App/EditorUpdater`
  (`context/infrastructure.md`, section 5).
- `PandaEditorKit`: the editor layer for the editor parts of modules: form widgets, `EditorHost`,
  the `EditorExtensions` registries and the entry point of an editor part (`context/plugins.md`).
- `PandaSDK`: the public C++ SDK for user scripts and exported games. The SDK package carries
  headers, prebuilt static libraries, engine resources and the sources of the built-in modules;
  it is distributed without the engine sources.
- The editor-side API of the engine libraries (`#ifdef PND_EDITOR`: material inputs, asset
  documents, the editor's view of assets) is the CMake option `PANDA_EDITOR_API`, on by default
  on desktop: the editor and the authoring tools that build the engine as a subproject need it.
  The SDK build scripts switch it off, so the SDK libraries and the games carry no editor code on
  any platform; `PandaEditor` and `PandaEditorKit` are configured only with it on. The option
  changes the layout of engine classes (the virtual functions of `AssetHandler`, the fields of
  the material and shader assets), so everything that links the engine must be compiled as its
  libraries were. Inside a build tree the define is PUBLIC on `Panda`; an SDK package says it
  next to its libraries (`_PANDA_SDK_EDITOR_API` in `lib/<platform>/PandaSDKBackend.cmake`,
  written by the tree that packed them) and `PandaRuntimeConfig.cmake` gives `PND_EDITOR` to what
  an exported game compiles itself — its scripts and the engine parts of its modules. So the
  package target built in a developer's engine tree (`PandaSDKPackage`, with the API on) yields
  a game that works like one built from the libraries of the SDK scripts; without the mark its
  modules called the asset handler through a virtual table of the other layout, and the clips
  of a game loaded while no sound played.
- The oldest macOS or iOS a game runs on is the one the libraries of its SDK are built for, and
  is named in one place: the tree that packs the SDK (`CMAKE_OSX_DEPLOYMENT_TARGET` — 14.0 for
  macOS in the root `CMakeLists.txt`, 15.0 for iOS in `scripts/build_panda_sdk_common.sh`). The
  package records it beside the libraries (`_PANDA_SDK_DEPLOYMENT_TARGET` of the same
  `PandaSDKBackend.cmake`) and `PandaRuntimeConfig.cmake` gives it to whatever is built with the
  SDK — the scripts of a project, an exported game — unless that asks for a newer one. Neither
  the editor nor the export scripts of a project name a version: one that named its own built a
  game for iOS 14 against libraries for iOS 15, and one that named none built a Mac game for the
  system of the machine alone. The compilers, Xcode and the tools of the languages (swiftc,
  cargo, zig) all read that one variable.
- `Modules/<Name>`: engine modules (`Modules/Physics`, `Modules/Terrain`, `Modules/Particles`, `Modules/Audio`). The engine part of a
  module is written against the engine API, the editor part against `PandaEditorKit`. Modules are
  static libraries built by `panda_package()` (`PandaSDK/cmake/PandaPackage.cmake`); there is no
  dynamic loading. The editor links both parts and registers them through the table of built-in
  modules that its build generates (`PandaBuiltinModules.cpp`, `Panda::builtinModules()`). The
  smoke test `PandaSmoke` links the engine parts of the physics and terrain modules. An exported game compiles
  the engine parts of the modules enabled in the project from the sources shipped in the SDK
  package and registers them through the generated `pandaRegisterModules()`. Details are in
  `context/plugins.md`.
- `PandaUI`: the retained-mode UI library, independent of Panda, Miren and Fern
  (`context/pandaui.md`); its gallery, `PandaUI/examples/gallery`, is a library the editor shows under
  Help → UI Gallery. What draws it with Miren and feeds it the events of a window of Fern is its
  backend, `PandaUI/backends/fern-miren` (the target `PandaUIFernMiren`): a library of its own
  that knows nothing of `Panda`. The engine links it for every UI — of a game, of the editor, of
  a tool — and gives it the two programs it bakes (`Panda/UI/UIPrograms.hpp`).
- `Vendor`: third-party dependencies of the engine. What one of the libraries that build alone
  needs lives in the folder of that library (`Rain/Vendor`, `PandaUI/Vendor`, `Miren/Vendor`):
  PandaAsync, Fern, Miren, Rain and PandaUI are each a complete project with a read-only mirror
  (`context/infrastructure.md`, decision 12).

### Dependency direction

- `Panda` does not depend on `PandaRuntime`; `PandaEditor` does not depend on `PandaRuntime`.
- `PandaUI` is independent of the engine, the platform and the render backend. What joins an
  independent library to another one is never inside either: it is a target of its own — the
  backends of PandaUI; `PandaUIFernMiren` depends on `PandaUI` and `Miren` and never on `Panda` —
  or it lives on the application or engine side. The engine links PandaUI for the draw-list and
  event types of the script ABI, and its backend on Fern and Miren for the input and the drawing
  of every UI; the dependency never points the other way.
- `Fern` does not depend on `Miren` or on any GL loader: it creates the GL contexts and knows
  their loader (`GraphicsContext::getProcAddress`), and `Miren`, the one that calls GL, loads the
  OpenGL functions (glad) once through it, on its render thread with the context current. `Miren`
  depends on `Fern` for the context interface, never the other way. GL has no question for the
  size of the back buffer of a window, so its context answers it
  (`GraphicsContext::getDefaultFrameBufferSize`, in pixels): the window tells its context on its
  own thread when the buffer changes, and the renderer reads the answer on the thread that draws
  — for a view that names no viewport.
- Editor logic lives in `PandaEditor`. Runtime asset loading lives in `PandaRuntime` and reads
  the cooked data of the game — one pack — not authoring formats (`context/export.md`).
- `PandaEditorKit` depends on `Panda` and `PandaUI`, not on `PandaEditor`: the editor implements
  `EditorHost` and walks the registries; domain UI (terrain) lives in the editor part of its module
  and knows only the Kit and the engine.
- The entry point belongs to the application (the game or the editor), not to Fern. The export
  template carries the platform entry points for desktop and mobile
  (`PandaEditor/resources/Templates/GameProject/Export/EntryPoint/`).
- An application outside the tree builds the engine as a CMake subproject:
  `add_subdirectory(<checkout> panda EXCLUDE_FROM_ALL)` with `BIN_DIRECTORY` and
  `PANDA_APP_SHADER_ROOTS` (`cmake/shader_bake.cmake`) set before it, then `add_app()` and the
  engine targets as in the tree. The engine's own applications are configured only when the
  engine is the top-level project (`PROJECT_IS_TOP_LEVEL`); its CMake refers to the engine root
  as `PANDA_ROOT_DIRECTORY`, never `CMAKE_SOURCE_DIR`.

### Project model and worlds

- A project contains no absolute paths. `.Panda/project.json` is the project scope of the
  settings model (`context/plugins.md`, the `settings` registry): one JSON object. Its keys
  the editor owns are the fields of one struct, `ProjectSettings` (read as fields:
  `documents.projectSettings().name`; `settingsField` registers each under its key) — `name`
  (the name of the project; a folder whose file has none is not a project and is not opened),
  `startWorld` (the world the game starts in), `shaderFeatures`, `disabledModules` (the ids of
  the modules the project switches off) and `mcp` — the editor's own, `editorOnly`: the export
  does not give them to the game —; then what a frame of the game may cost, the sections the core
  and the modules register for the game (`shadows`, `ambientOcclusion`, `occlusionVolume` —
  `Panda/Renderer/RenderingSettings.hpp`; the Terrain module's `terrain` and `flora`). The engine
  reads those through `GameContext::getProjectSettings()`: in the editor the store of this file
  (an edit applies at once, Save writes it), in a game what the export put into its manifest from
  the saved file (`RuntimeManifest::projectSettings`, `SettingsMapper::encodeGameSettings`). The
  editor scope is the same: `EditorSettings` (`viewport`, `appearance`, `updates`,
  `externalTools`, `toolchain`). A world has no settings: what it looks like is components of its
  entities (the sky, the sun, the camera, the wind — "World: registry owner", "The main one of a
  kind"). A form of the Settings window edits a copy of its part — a field, or a field of a field —
  and writes that part alone into the struct as the store has it then (`fieldCopy`, `writeField`,
  the Kit's `editSettings`), so one form never writes back what another changed. The state
  of the last session (`ProjectSession`: the worlds that were open, in tab order, with the pose
  of the editor camera in each and the way it is controlled there, the one that was active, where
  Play starts the game, and what the Export window was last
  set to) is `.Panda/session.json`, outside version control. A project with no session yet — a new
  one, a fresh checkout — opens its start world; from then on it opens the worlds of its session
  and nothing else, and a session that names none (the last tab was closed) opens the editor with
  no world. An entry without a camera gets the camera of a new world. The editor's own files are
  in the user data directory (`SystemTools::userDataDirectory()`): `settings.json`, the editor
  scope (`viewport`, `appearance`, the sections of modules), written on every change, and
  `session.json` (recent projects, the window, the dock layout: the panels and their docks, the
  split weights, the active tab of every dock including the center, the open tabs of assets and
  of the documents of the registry, what the world tab shows beside its middle and the dock that
  had the keyboard focus — restored after the tabs are reopened, since each one selects itself as
  it opens; a layout saved for another model of the window — `DockLayoutState::MODEL` — is not
  applied, the window opens with the defaults).
  The stores (`TypeContext`) of both scopes are file documents (`SettingsFile`, below); they
  read and write their files with `SettingsMapper`. `ProjectLoader` is the life of the project:
  opening, creating and closing it, its modules, its script build, its shader features and the
  two sessions. Before the project leaves — a switch to another project or Close Project, both
  through `ProjectLoader::releaseOpenedProject` — the loader tells the application
  (`ProjectLoaderOutput::loaderWillCloseProject`), and everything that holds an asset of the
  project lets go while the registry is still there: the game stops, the build that runs is
  forgotten (`ProjectBuilds::projectWillClose`), the selection is cleared, the asset tabs close,
  the Settings window closes, the previews are dropped. After that the worlds go, then the
  scripts (`ScriptEngine::terminate`: the library is of the project, and a loaded one would take
  the fields of the next project's worlds for fields that are gone), then the registry of the
  assets. A reference kept across this point names an asset the next project does not have.
- **The assets of a project are the files of its `Assets` folder**
  (`AssetHandlerEditor::ASSETS_FOLDER`): the registry is built from that tree, the Content Browser
  shows it. What lies elsewhere in the project — the scripts, the Export project and what it
  builds, the pictures of a README — is no asset and gets no sidecar. A world saved outside the
  folder is still a file the editor edits; nothing can refer to it.
- Several worlds (scenes) are part of the project model, and there is no list of them: the game
  starts in the start world and carries the worlds it can get to from there — the ones a script
  field holds (`context/export.md`, "The cook").
- World files are ordinary assets: Content Browser, drag and drop, script fields, loading by
  the handle a field gave from the SDK.

### Editor UI: panels, MVC, Input/Output

The reference implementation is `PandaEditor/src/UI/`. There are three layers:

- **Model**: the source of truth: engine types plus the selection of the editor,
  `Editor::selection()` (`PandaEditorKit/Selection.hpp`): the selected entities of the world the
  editor shows and, apart from them, the selected assets of the project (neither takes the
  other's place), and the selected entities as one body for the gizmo (the median, the entities a
  drag moves). One object for
  everything editor-side: the viewport picks into it, the gizmo and the outline read it, the
  panels and the tabs show it, the editor parts of modules ask it. It calls nobody back: who
  shows the selection compares `version()` once a frame (`EditorController::syncSelection`). The
  engine core knows no selection: a world command deletes or moves entities, and the editor
  follows after it ran (`refreshFromWorld`: what is gone leaves the selection, the median is
  found again). The model does not depend on the views.
- **View**: a panel built on PandaUI (base class `Editor::EditorView`: `addSubviews` /
  `setupLayout` / `setupStyle`; `themeChanged` calls `setupStyle`). Colors are
  `PandaUI::ThemeColor`: a token of the theme (`ThemeColor::border`, the model of UIKit's dynamic
  colors) is resolved every time the view draws, so a divider, a card or a tinted label follows a
  theme change with no code. The token is the only spelling of a theme color: there is no free
  `theme()` accessor any more (removed in October 2026 so that nobody wonders which of two
  spellings to use). A `Color` value is asked for explicitly where one is needed right now — a draw
  primitive, a computation — with `ThemeColor::textDim.resolve()`; `Theme::current()` is the whole
  theme as values, for the scheme editor and for a color derived from several, never for storing.
  `themeChanged` is for state DERIVED from the theme (a rebuilt card, a cached texture). A view
  that was out of the tree during a theme change (the hidden start screen, a replaced tab content)
  catches up when attached: every view carries the theme generation it was styled under
  (`PandaUI::themeGeneration()`). Geometry comes from `PandaUI/Core/Style.hpp` — the GPUI scale:
  `Radius::sm` (4) for buttons, inputs, rows, chips and section headers, `Radius::md` (6) for small
  plates, `Radius::lg` (8) for popovers, dialogs and cards, `Spacing::*` on a 4 px grid, and two
  shadows, `Shadow::popover` and `Shadow::modal`, applied with `applyElevation(view, Elevation)`;
  everything else is flat. Fonts are two roles, `FontFamily::Sans` (the UI text) and `Mono`
  (numbers, paths, code), plus any name through `fontFamily("…")`; the editor binds the roles from
  the APPEARANCE settings (`EditorAppearanceSettings::uiFont`, `monoFont`, `uiFontSize`) — any
  family installed on the machine (`Fern::Fonts`, the catalog of the system font folders), the
  bundled Inter Display and JetBrains Mono by default; a glyph the chosen face lacks is drawn from
  the bundled one (the fallback chain of `FontAtlas`: an atlas holds Latin, Cyrillic, general
  punctuation, a list of UI symbols — arrows, key glyphs, the minus sign, ■ ▶ ●, ★ ☆, ✓ ✗ — and
  the narrow no-break space, and stores no glyph for a codepoint the face does not have, so the
  chain is reached instead of a box; a no-break space is the exception, a face without one keeps
  its own space for it — `context/pandaui.md`, "Structure"), the size scales every text through
  `Context::textScale`, and a change re-measures the tree like a theme change
  (`Context::fontsChanged`). A font of the project is an asset (`FontAsset`): the font tab draws it
  with an atlas of its own (`EditorHost::assetFont`), games take it through `Bamboo::UI::font`
  ("SDK API" below). A view is passive: it sends intentions out through its own `Output`
  interface and receives data through setters (its input). It makes no decisions about the model.
- **Layer and appearance** (`PandaUI/Rendering/Layer.hpp`, `PandaUI/Core/Appearance.hpp`).
  `Layer` is the visual layer of every view, what CALayer is to a UIView: a background color, a
  two-color gradient (`LayerGradient`) or an image over the fill (`LayerImage`: a texture or a
  part of it, stretched or in nine slices with caps in texture pixels, tinted), per-corner radii
  (`CornerRadii`; a uniform radius takes the analytic SDF path, differing ones are tessellated), the
  border inside the bounds, the shadow, the opacity and the clip — `clipsToBounds` with corner radii
  clips the subviews by the rounded shape, each corner its own (the renderer carries the innermost
  rounded clip of the chain as `DrawCommand::mask`, the UI shaders fade the pixels outside it; the
  scissor rect still covers the rest). `Label` draws decorations as more passes of the glyphs: `TextOutline` (eight
  directions) and `TextShadow`; neither changes the layout. The widgets carry their look in
  appearance structs (`ButtonAppearance`, `TextFieldAppearance`, `SwitchAppearance`, …, one per
  widget, next to its class): the colors (theme tokens by default, `ThemeColor::withShade` for a
  derived tone), the per-state plates (`LayerStyle`: fill, gradient, image, border), the fonts
  and the geometry that used to be compile-time constants. `Widget::defaultAppearance()` is the
  look of every instance created from now on — the editor's by default, so the editor changes
  nothing; a game edits it once at start (`Label::defaultAppearance().font` for the face of the
  whole UI, `Button::defaultAppearance(ButtonStyle::Neutral)` for the plates) and every control
  follows; `setAppearance` restyles one instance. `ButtonStyle` is a preset of the appearance,
  `ButtonSize` its metrics (`Button::defaultMetrics`). The themes stay what they are, colors; the
  appearance is the shape too. The gallery (`PandaUI/examples/gallery`), section "Skins", is the
  proof: the same controls with
  the editor look and with the "Fantasy" skin (procedural nine-slice plates, a serif face of the
  system, outlines, gradients, a rounded clip) side by side.
- **Coordinator** (`EditorController`), the workspace of an open project: it builds the chrome
  (the panels, the docks, the tabs), keeps it in step with the application once a frame and is
  the host of the editor parts of modules (`EditorHost`). **The window**: the files of the
  project on the left, the whole height of it (the Content Browser, a list by default — the
  project panel of VS Code and Zed); the tabs of the documents in the center; the output of the
  builds (Output, CMake, Statistics, Profiler) in the dock under the center, hidden until it is
  asked for (a build, its button in the strip, ⌘J — `window.toggleBottomPanel`); the right dock
  for a document that is edited with the world in sight (the form of a terrain: its brushes work
  in the Scene), there while it holds a tab (⌥⌘J — `window.toggleRightPanel`). **Every kind of
  window names the dock it opens in** (`Editor::Dock`, `PandaEditorKit/Dock.hpp`): a panel in the
  layout it is listed with (`EditorController::buildLayout`), the tab of an asset by the kind of
  the asset (`AssetKindUi::dock`), a document of the registry by its type (`DocumentType::dock`)
  — the center unless it says otherwise; the worlds live in the center. A command opens a window
  in that dock (a double click on a file or on a field that names it, a menu, `show` of the MCP
  server), the "+" of a dock opens a document of the registry in that dock, a tab that is open
  comes forward where it stands, and the saved layout keeps the place of every open tab — a tab
  the user moved stays where it was put. Where a kind was moved is not remembered: a kind opens
  where it is declared to. **A world tab is the world** (`WorldEditorView`,
  `UI/Documents`): its tree (`HierarchyPanelView`) on the left, its World view — or its Game — in the
  middle, the inspector of its selection (`EntityEditorView`) on the right, the document outline
  and the inspector of Interface Builder inside the tab of the file; there is no Hierarchy panel
  and no tab of an entity. One instance of it lives in the tab of the active world and moves with
  it (`WorldTabs::sync`); the tree and the inspector are shown and hidden by the commands of the
  Window menu and by two buttons in the bar of the tab — at the right of the tab bar of the
  center, before its "+", while a world tab is in front (`DockManager::setTabToggles`, the editor
  actions of a code editor's tab bar; the two signs of a column at the left and at the right).
  The visibility strip at the bottom of the window is for the panels of the docks, not for what
  lives inside a tab. Whether the two show and the shares of the three columns are kept with the
  layout. **A maximized zone** (the button at the end of a tab bar, ⇧Space —
  `DockManager::maximize`) takes the work area between the toolbar and the strip, which stay:
  Play, Stop and the switch of the world tab are in the toolbar. It hides no dock; a panel of
  another dock asked for (its button of the strip, a key of the Window menu, `showPanel`) ends
  it, and so does a tab opened or brought forward in another dock. What the user
  does goes to the part it belongs to, each the `Output` of its panels and a file of
  `PandaEditor/src/UI`:
  `EntityActions` — the Hierarchy and the inspector (create, duplicate, copy and paste, delete,
  reparent, rename, the transform, components, scripts; every edit a command of the world's
  history; and the worlds placed in worlds: instances, Save as World, Unpack, Revert, Apply —
  `context/instances.md`, "The editor"); `AssetActions` — the Content Browser (select, create, rename, move, duplicate, import of
  files, reimport, delete — assets and folders — and the question before a deletion); `WorldTabs` — the open worlds as
  tabs of the center; `Panda::ProjectBuilds` — the CMake panel. The toolbar and the viewport
  overlay are answered by the coordinator itself. A part changes the model and EXPLICITLY asks
  the workspace to update what shows it (`refreshFromWorld`, `selectionChanged`,
  `refreshAssetPanels`; retained mode: no subscriptions, no reactivity). Panels do not know
  about each other. An edit of the inspector goes to the selected entities
  (`EntityActions::targets`); the form is built again only when the selected entities change, or
  the world under them does (`EditorController::refreshInspector`): a file selected in the
  Content Browser leaves the form as it is — where it is scrolled, the field with the caret. A
  change of the selection,
  whoever made it (a pick in the viewport, a row of the Hierarchy, Add Child), reaches the
  panels at once when the chrome made it and once a frame otherwise
  (`EditorController::syncSelection` → `selectionChanged`); a single selected entity is revealed in the Hierarchy — its
  ancestors expand and the tree scrolls to its row when it is out of view
  (`HierarchyPanelView::revealEntity` → `TreeView::revealItem`, applied after the rows are
  rebuilt). A multi-selection has no primary entity and moves nothing. The tree is the tree of
  the root of the world (`setRootEntity`); in Play the synthetic top of the running world. **A world tab comes back as it was left**: when
  another world takes its place (`FileDocumentsOutput::documentsWillActivateWorld`) the tab keeps
  what it shows of its world — the open branches of the tree, where it is scrolled, its search, the
  selected entities (`WorldTabState`; `HierarchyPanelView::captureState`) — and gets it back when
  its world is active again (`EditorController::worldDidActivate`). The history of the selection
  (Back and Forward of the toolbar) is of the entities of the world in front, and another world
  starts another history.
  **A selection gesture of the viewport is one thing from the press to the release**
  (`ViewportView`, `RectSelectPhase`): the press picks what is under the pointer, a move within
  the click slop changes nothing (the hand trembles), a move past it stretches a rectangle, the
  release commits — a click with the point of the press, so a click selects one entity however
  the view moved under it. The inspector is a column of the tab: a selection does not change
  the frame of the World view. A gesture whose view did change its frame (the window was resized under
  it) is dropped (`RectSelectPhase::Drop`), not committed.
- **Application** (`EditorLayer`): the frame and the events, and the owner of the parts the
  editor is made of — the file documents (`documents()`: the open worlds, the settings, the
  assets) and what Save and a reload from disk do to them (`documentActions()`), the project (`project()`),
  its builds (`builds()`), the viewports (`viewports()`), the UI host (`ui()`) and its look
  (`appearance()`), the commands (`commands()`), the plugin store. They are public: the
  coordinator and the MCP server work with the parts themselves — a world tab holds the
  `WorldFile` it shows, the palette lists the menu bar's own items — and ask the application
  for what joins several of them (Play and Stop, the world on screen, the project in the
  window, a restart). There is no interface between the chrome and the application and no copy
  of the application's state on the chrome's side: the layer is one object with one user of
  each kind, and an interface with one implementation only repeated every call three times.
  What a part does by itself is in the part, not in the layer: the layer starts and stops the
  parts, gives each frame and each event of the window to the one it belongs to, and keeps what
  is between them.
  - `PlaySession` — the game inside the editor: the playing copy of a world, the UI of
    the game over the Game surface, the input of the window while the Game has it, the world a
    script asks for, a script that quits. It knows the game and the viewports, not the editor
    around them: `EditorLayer::play` and `stop` put the editor's own steps (the selection, the
    World view, the panels, the Game in the middle of the world tab) around `begin` / `run` / `end`.
    The copy is made of the world on screen (`begin(World &)`) or of a world of the project by
    its asset (`begin(AssetId)`: the start world, "Where Play starts" below). Every world the
    game gets by its asset — that one, and a world a script goes to — comes through one reader
    the layer hands in (`PlaySession::WorldReader` → `FileDocuments::copyWorld`): the open
    document of the file with its unsaved edits, else the file, read the way a document reads
    it, so the worlds placed in it are there. `worldAsset()` names the world the game is in.
  - `DocumentActions` — Save, Save All, the reload from disk, the revert and the
    unsaved-changes gate, written once over `FileDocument` (below).
  - `DiskWatch` — the files the editor works on, followed: what changes on disk is taken by
    itself ("Editor: reload from disk", below).
  - `EditorAppearance` — the theme and the icons of the installed plugins, the fonts of the
    APPEARANCE settings, applied to the UI host.
  - `EditorStatistics` — what the Statistics and Profiler panels and the status of the
    visibility strip get, at the pace a person reads. The status is a setting (APPEARANCE →
    System Status, `EditorAppearanceSettings::showSystemStatus`): off, nothing is sampled for it.
  - The start screen chooses a project by itself: `StartScreenController` opens, creates and
    forgets projects through the loader and says what came of it in its status line.
  The world on screen is not a state of its own: `shownWorld()` is the playing copy while the
  game plays and the world being edited otherwise, and what points at a world — the selection,
  the World view — is pointed again where that changes (Play, Stop, another active world).

#### The document model

One file — one document; a tab is a view of a document. The model has two layers.

**File documents** (the application layer) are the files the editor holds in memory: the open
worlds, `project.json`, `settings.json` and every loaded asset. A file document
(`FileDocument`) answers five questions — its title and path, whether the memory has unsaved
edits (`isDirty`), whether the file is another one than the editor last read or wrote
(`isChangedOnDisk`, a `DiskStamp` per file: the time of the file differs — a newer one, or an
older copy put back with the date it had), and it can `save` (memory → file) and `reload`
(file → memory). A document owns what its file is in memory and reads and writes the file
itself. Everything of the model is in one place, `PandaEditor/src/Project/Documents/`:

- `FileDocument.hpp` — the interface and `DiskStamp`;
- `WorldFile` — a world and its `.world` file (and the pose of the editor camera in it). A
  world has one root (`root()`), and under it any number of entities. It is read and written
  through `Instances::load` / `Instances::save`, where the instances of worlds a file holds
  become entities and back, and a file with several entities at the top gets a root made for
  it (`context/instances.md`);
- `SettingsFile` — a settings scope and its JSON file: `settings.json` of the user (the editor
  scope, written on every change) and `.Panda/project.json` (the project scope, edits wait for
  Save, and the file is written on Save only — never at the close of a project or the exit, so
  a file the user did not ask to change keeps its keys, its order and what the editor has no
  type for);
- `AssetFile` — a loaded asset and its file. The asset database owns the asset (a texture the
  renderer uses exists without a document), so this document is a view made when needed;
- `FileDocuments` — the one owner: the two settings files and the open worlds, the asset
  documents on demand, and `list()` — every document that needs attention in the order of
  a reload (the settings, the assets, the worlds). It follows up the reads and writes of its
  documents for the project (the asset registry; the start world — a project without one takes
  the first world read or saved that has a main camera) and tells the editor through
  `FileDocumentsOutput` (`EditorLayer`): another world is active, the active world got another
  content, a settings file was read or written (the editor applies its scope, the loader the
  shader features of the project), the pose of the editor camera. `EditorLayer` owns it;
  `ProjectLoader` opens and closes what is in it with the project.

A file document exists without a tab (a loaded texture, the settings with their tab closed).

**The open worlds.** A project has any number of worlds open, each a `WorldFile` — or none: a
world is a document like any other, and its tab closes like any other. At most one is
**active** (`FileDocuments::activeWorld`, null when no world is open): the editor shows and
edits it and Play plays its copy — or, asked to, a copy of the start world in the same tab
("Where Play starts") — (the export does not look at it: it cooks the start world of
the project from its file). Opening a world (`openWorld`) adds it next
to the open ones and drops nothing, so there is no unsaved-changes question. `newWorld` adds a
world with the starter content (not an edit: the world is clean until it is touched);
`closeWorld` drops one — its neighbor becomes the active one, and after the last world none
is. A project opens with the worlds of its session, and with none when the session names none; one
with no session yet opens with its start world.
With no world open the center of the editor is empty but for a quiet "+" (New World, the
panels), Play is off, and the panels have no world to read
(`EditorController::setActiveWorld(nullptr)`); the engine side of the editor points at an empty
world that is not a document (`EditorLayer::editingWorld`), so nothing there needs to know the
case. `EditorLayer` follows the list through `documentsWillActivateWorld` (the tab of the world
that goes keeps what it shows of it), `documentsDidActivateWorld` (another world is shown, or none:
the panels follow, and the tab of the new one gets back what it kept) and `documentsDidLoadWorld`
(the active world got another content). A world shown for the first time brings no place for
the editor camera: the editor looks at it from its main camera (`documentsLookAtWorld`). The
game plays a copy of the active world, so that world does not change while the game runs: a tab
click is refused, a command that changes it (open, new, closing the active tab) stops the game
first. The entity actions keep the one root of the active world (new entities, pasted ones,
placed worlds and models go under it; it is not deleted, moved or duplicated); while the game
plays they leave the running world alone in that. A saved world reaches its instances in the
other open documents at once (`AssetHandlerEditor::worldChanged`).

Three operations are written once over them, in `DocumentActions`, whatever the file is:

- **Save** (Cmd+S) writes the document of the tab with the focus; **Save All** (Cmd+Alt+S, the
  toolbar button) writes every dirty one (`saveAll`). A file changed on disk since the editor
  read it is never overwritten in silence: the save asks which version stays
  (`resolveConflict`: Save / Discard / Cancel). A file is written whole or not at all
  (`Fern::writeFileAtomically`: a new file next to it, flushed, renamed over it — the same for
  every file the editor writes for the user: sidecars, the keymap, the sessions, a world an
  Apply wrote into, the files of a new asset): a full disk, a read-only file or a crash on the way
  leave the old file as it was, the document stays unsaved and the log says why. The scrap
  of such a write (`.<name>.<process>-<n>~`) is what the disk watch leaves alone.
- **The reload from disk** rereads what changed there. The user has no command for it: the
  editor does it by itself when the files change under it, and leaves a document whose memory
  has edits too as it is (`takeDiskChanges`, the disk watch below). An agent asks for it with
  the `reload` tool, which stops at such a document and names the conflict (`reloadFromDisk`).
- **The unsaved-changes gate** (`runAfterUnsavedQuestion`) stands before everything that drops
  the memory — another project, closing, quitting: it names the dirty documents; Save
  writes them, Don't Save lets the action drop them (the project settings, which outlive the
  action, go back to their file), Cancel stops the action. A save nobody asked for (the session written on exit or project
  switch) leaves a settings file changed on disk alone.
- **Backups** (`FileDocuments::backUp`, `DocumentBackups`): the game code runs in the editor's
  process, and a crash of it — or of the editor, or a kill — must not take the unsaved edits
  along. Every open world with unsaved edits has a copy of its text aside: not in the
  project — in the user data directory, a folder per session of the project
  (`Backups/<project>-<hash of its path>/session-<time>/`: the texts and `backups.json`, which
  names the file of each copy, or none for a world that has no file yet, and the time of that
  file the edits were made over). The session holds the lock of its folder (`Fern::FileLock`,
  which the system lets go however the process ends). Copies are written when Play starts and
  before a script build is loaded — the moments new game code runs — and at the pauses of the
  work (`BackupSchedule`): the serialization is on the main thread and grows with the
  world (20 000 entities: 1.8 s in a debug build), so it waits for a pause of the input, and what
  the last copy cost sets how long — ten seconds apart at least, a hundredth of the time at most,
  a pause three times the copy; a cheap copy also comes within a minute to a user who never
  pauses. A world that did not change since its copy is not written again (`World::getRevision`).
  Save, Reload and closing a world take its copy away; an orderly end of the session — Don't Save
  included — removes the folder. A folder whose lock is free was left by a session that did not
  end so: when the project opens, the question names its documents (Restore / Discard; Escape
  asks again at the next open). Restored, a copy is unsaved edits of its document — the open one
  of the file, else a new document of it, a new world for one without a file — made over the
  file as it was then: a file changed on disk since is asked about at Save, the usual conflict.
  Another editor with the same project open keeps its own folder, locked, and is never taken for
  a crash. The copies cover the worlds, where the long work is; the edits of an asset
  form and of the settings are not copied.

**Tab documents** (`Document`, `PandaEditorKit/Document.hpp`) are what the tab chrome
(`EditorTabs` over `DockManager`) needs: a title and an icon, a view, `isDirty`, `save`,
`revert`, an undo stack, `refresh` (the form rereads the data after undo/redo or a reload) and
`filePath`. They delegate the file side to the file document behind them. The dirty dot, Cmd+Z
and the close question (Save / Don't Save / Cancel) come from this interface. The context menu
of a tab — and of an asset in the Content Browser — starts with the file: its path (a click
copies it), Open in External Editor and Reveal in File Manager. A tab whose file is an asset of
the project (a world, a material) has Reveal in Content Browser too: the browser comes
forward, opens the folder of the file and blinks its cell. The external editor is a
setting of the editor scope (`externalTools.editor`: a command such as `zed`, a path, or empty
for the system default; `SystemTools::openInEditor`); a binary asset opens its text sidecar
(`.pmeta`), a shader opens both files of the pair. A double click on an asset the editor has no
form for — a shader, a registered file of no kind — opens it there too
(`ContentBrowserOutput::contentDidRequestOpen`), and its form in the inspector says what
it is and has the same button: the editor has no text editor and does not grow one — a shader is
read and written in the external editor, the rest of the engine only names it (the field of a
material, the picker).

A file may be opened at a line (`EditorHost::openInExternalEditor(path, line, column)`): the
output of a build names places, and each is a link (`BuildLogView`, the list of lines the
CMake panel and the Export window show). What a place is, is not a list of the messages of the
compilers: `Panda::findBuildOutputLocation` takes the first `<path>:<line>[:<column>]` or
`<path>(<line>[,<column>])` of a line whose file is there — written in full, or relative to
the build folder or to the cmake project —, so the compiler, cmake and any other tool are read
alike and a time of day or a piece of code is never a link. How an editor is told the line is
`SystemTools::openInEditor`: the editors of the settings list each in their own way, any other
by a command line with `{file}`, `{line}`, `{column}` written as the setting; on macOS an
editor that is installed as an application only is reached through the command line tool
inside its bundle. An editor that cannot be told a line opens the file.

A tab that edits a file of the project is titled with the name of that file (`world.world`,
`bark.mat`): the title answers "what will Save write". The tabs that are tools keep the name of
what they show — the Plugins and the UI Gallery tabs.

When the selected tab of a dock closes, the tab shown before it comes back
(`DockManager::lastShownIn`; with none, the tab that took its place in the row). A closed
Plugins or asset tab returns to the world that was being edited instead of activating the first
world of the row.

The tab documents:

- a **world** (`WorldDocument` of `UI/WorldTabs`, one per open world): a tab of the center
  dock, titled with the name of the world file (`world.world`; `Untitled World` before the
  first save), dirty is the world's change flag, the undo stack is the world's, Save writes the
  world file (a world without a file yet asks for one), closing the tab closes the world (with
  the question when it has edits). `WorldTabs` is the whole of it: the tabs follow the loader's
  list and the active world follows the selected tab (`WorldTabs::sync`, once a frame: a tab
  callback never rebuilds the docks it is called from). What a world tab shows — its tree, its
  World view or its Game, its inspector (`WorldEditorView`) — is one instance that lives in the tab of
  the active world (the content of a world tab is a host panel, the view is re-parented into the
  active one), so a world tab stays in the center (`DockPanel::movable`; it is dragged to another
  place of its bar only). World tabs are reopened from the project session, not from the saved
  layout (`DockPanel::restored`); the layout only remembers that a world was in front. A world
  has no settings of its own: how it looks is components of its entities ("The main one of a
  kind" below), edited in its inspector. A system field of a material (the wind) names the
  component of the world that sets it, and its link selects the main one of it
  (`MaterialSystemValues::component`, `EditorHost::showMain`).
- the **inspector** of a world tab (`EntityEditorView`, not a document of its own: Save, Undo
  and the dirty dot are the world's) — the form of the selected entities: the name, the
  transform and the scripts are the form's own, every component section comes from
  `componentInspectors` — the core registers its camera, lights, sprite, meshes, sky and wind
  there (`registerCoreComponentInspectors`) the way a module registers its components, and
  there is no other path. A script section is never
  empty: it shows the published fields of the class, or says that the class publishes none and
  how to publish one (`PANDA_FIELD`), or — for a class the loaded script build does not have —
  that the script is not in the build. A field is a row; a list field is a header (the count,
  the button that adds an item) and a row per item with the editor of one value and the buttons
  that move it up and remove it — one value editor (`makeScriptValueEditor`) serves both
  (`UI/Documents/ScriptFieldEditors`). The rows of a list share a model that reads the value
  from the world at the moment of an edit. The header is a drop target: assets of the kind of
  the list (`asset.<kind>`; out of `asset` — a selection of several kinds — and of `folder`,
  those that are of the kind) and entities (`entity`) become items at the end, in one step of
  the history. An item row is dragged by its index (payload `scriptList.item`, the model as the
  source — a row of another list does not take it) onto another row and takes its place. A link
  under the fields opens the source of the class in the
  external editor (`EditorHost::scriptSource`: the file of `Scripts/` with its
  `REGISTER_SCRIPT`). The form is read again when the scripts are rebuilt
  (`ProjectLoaderOutput::loaderDidReloadScripts`). The edits dirty the world and go into its
  stack;
- an **asset tab** (`EditorTabs::AssetDocument`, a tab of the dock of its kind — the center
  unless the kind names another): the document of the
  asset — dirty state, Save and revert through `AssetDocuments`, the undo stack per asset, the
  form of `AssetEditorView` (a column of the width a form reads at, in the middle of a tab of any
  width) with the editor of the kind from `EditorExtensions::assetKinds` (the core kinds —
  texture, material, postprocessing, mesh — register theirs in `CoreAssetEditors` the same way
  as the modules). It opens by a double click on the file (Open in its menu, a double click on a
  well that names the asset — the tooltip of the well says so —, Go to: `EditorHost::openAsset`);
  a click only selects. A world opens in a world tab, a file the editor has no form for in the
  external editor. A form
  with much in it is pages one enters (`FormPageRow`, `makeFormPath` of the Kit): a row per part,
  the path back over the page; `AssetEditor::page` names the page a build made, and the tab shows
  another page from its top and the same one where it was scrolled to. A row of a form whose
  field has a least width (a well of an asset or of an entity) puts the field under its label in
  a form too narrow for both in a line (`PandaUI::PropertyRow`);
- the **project settings** (`ProjectSettingsDocument`): `.Panda/project.json` — the sections of
  the project scope, its own undo stack, dirty (the flag lives with the file document) until
  Save or the close question, revert rereads the file; a saved change of the shader features recompiles the shaders of the project
  (`context/shader-features.md`);
- the **editor settings** (`EditorSettingsDocument`): the sections of the editor scope, applied
  and saved by every edit — no dirty state, no undo; `settings.json` edited by hand is reread
  by the disk watch. The VIEWPORT section is also the Display
  popover of the viewport overlay, as tall as the section (`SettingsSectionsView::setSizesToContent`)
  and scrolled only in a window too short for it;
- the **Plugins tab** (`PluginsDocument`, `PluginsView`): the Extensions page of Zed over the
  plugin store (`Project/Plugins/PluginStore`, `context/infrastructure.md` section 3) — search,
  filters, the catalog of the portal in pages, one card per plugin with its action; everything
  applies at once, no dirty state.

The clipboard of entities is text: Copy in the Hierarchy writes a fragment of a world file
(`{"entities": [...]}`, `WorldMapper::saveEntities`), Paste adds a fragment as new roots with new
ids (`loadEntities`, an undo step of the world). Both go through a scratch world and
`World::importEntity` (the cross-world form of the duplicate), so the fragment has one reader
and one writer with the world file. One project per process: File → New Window starts a second
instance on the start screen (`SystemTools::startNewInstance`, `--new-window`); the instances
share `settings.json` (guarded by the disk stamp) and `session.json` (the recent projects of
the other instances are merged on write). An instance says which project it holds
(`EditorLayer::syncWindowIdentity`): the window title is `<project> — <world file>`, the window
says whether a document is unsaved (the dot in its close button on macOS, a bullet after the title
elsewhere — `Fern::Window::setModifiedState`, looked at four times a second), and the
icon of the running application carries the project name (`Fern::setApplicationIconLabel`: on
macOS a band over the Dock tile, drawn into `NSApplication.applicationIconImage`; the other
desktops group the windows of an application under one icon and show the titles).

What the editor can create is one list per kind, made by `EditorController`
(`hierarchyCreateActions`, `contentCreateActions`; `CreateAction {title, run}`, the title is the
noun). File → New shows both lists after World (entities to the root of the open world, assets
into the folder the Content Browser shows); the context menus of the Hierarchy and of the
Content Browser show the same lists. A module's `AssetCreator` joins the asset list. The File
menu opens with what begins something — New, New Window — and the rest follows the separator.
In the Content Browser the list begins with Folder: the menu of the background makes things in
the folder shown, the New submenu of a folder makes them inside it. A folder is a directory of
the disk and nothing else — it has no id and no sidecar; deleting one
(`contentDidRequestDeleteFolder`) removes the assets under it through the asset database first,
so the files derived from them and the loaded objects go too, and then the directory.

The Content Browser has two modes, Finder's "as Icons" and "as List" (the buttons at the right of
its toolbar; `ContentBrowserView::Mode`). Icons: the folder tree on the left — the button at the
left of the toolbar hides it —, the breadcrumbs of the current folder in the toolbar, the grid of
the folder. **The folder tree needs room**: a browser narrower than 420 points — the column at the
left of the window — shows the grid alone, with the path in a row of its own under the toolbar,
and has no button for the folders (`ContentBrowserView::update` follows the width, not the dock:
the same column widened gets the tree back). A layout that cannot work is not offered. A path
longer than its row shortens from the head (`Ass… › Show… › Materials`). List: one tree of every
folder and file, the project panel of VS Code and Zed: a double click opens and closes a folder,
File → New puts an asset into the folder of the selected row. **The rows of the list are made
larger and smaller** — a pinch over the list, ⌘= and ⌘− with the keyboard in the browser
(`contentBrowser.zoomIn` / `zoomOut`), Larger Rows / Smaller Rows in the menu of its background —
from the 24 points of the Hierarchy to 72; a row of 30 points and more shows the picture of the
asset in the place of the icon of its kind, a list of the Finder with large icons
(`ContentBrowserDataSource::thumbnailOf`: asked for the rows on screen only — the tree binds no
others — and a row is bound again when its picture arrives, `TreeView::reconfigureItem`). The
mode, the folder tree and the height of the rows are remembered with the layout
(`DockLayoutState`: `contentBrowserView`, `contentBrowserFolders`, `contentBrowserRowHeight`), the
folder it shows with the session of the project (`ProjectSession::contentBrowserFolder`): a
project opens where it was left. The search of the toolbar looks through all of
Assets by name, in any case: the grid (or the list) shows what it found as one flat set, folders
first, by name as a person reads it, and the folder of each is its tooltip (a detail of the row);
a folder chosen in the tree, a found folder opened, or an asset revealed that the search did not
find ends the search. The order of the result is made once per scan of the tree, by its first
search (`ContentBrowserDataSource::m_byName`): a key filters it and sorts nothing (20 000 files in
a debug build: 1 ms a key, not the 120 of a sort). Find (⌘F) is of the panel that has the
keyboard: the Content Browser's search when the focus is in it (`contentBrowser.search`, on the
same chord before `hierarchy.search`), the Hierarchy's otherwise. Delete (Backspace) and F2 work
the same way: with the keyboard in the browser they mean its selection — what is selected goes
after the question of the part that deletes, a file the editor renames gets the rename dialog
under its cell (`contentBrowser.delete`, `contentBrowser.rename`, before the entity commands of
those keys). ⌘D (and Duplicate in the menu of an asset) copies the selected assets next to
them: a free name ("red 2.mat"; the pair of a shader as a pair), a new id and the settings of
the sidecar — the import of a texture, the materials of a model; a material carries its shader in its `.mat` (`contentDidRequestDuplicate`). A rescan keeps, by path, the
folders that were open and the rows that were selected in both trees — their rows are entries
of the tree, which the scan makes anew. Neither the Content Browser nor the Hierarchy has a
foot that counts what they show: a count nobody asked for is not drawn. The assets selected
anywhere — a reference field, Go to, an import — are highlighted where the browser shows them
(`ContentBrowserView::showSelectedAssets`).

**The icon of a world file says what the world is**, in the Content Browser, on the tab of the
world and in a field that names a world: the start world of the project (`Ic::AssetWorldStart`,
the globe with the sign of Play), a world with a main camera (`Ic::AssetWorld`, the globe: a
world a game can be in), a world without one (`Ic::Instance`, the cube of an instance: a part
of other worlds). One rule in one place — `EditorHost::assetIcon`, the icon of an asset where
its kind alone does not say enough, which the editor parts of modules ask as well. Whether a
world has a main camera is read from the text of its file (`Instances::summarize`: a camera of
its own entities, an `isMain` an instance sets, the worlds it places — a level whose camera
comes with the player placed in it counts), kept per file by its disk stamp
(`AssetHandlerEditor::worldHasMainCamera`) and asked for the rows on screen only; the rows and
the tabs look again when a world is written or changes on disk
(`AssetHandlerEditor::worldFilesVersion`) and when the start world is another one. A picker of
assets shows every world alike: its rows are made for the whole project at once, and reading
every world file to open a list does not scale.

Files of the file manager dropped onto the window (Fern `FilesDropped` on the three desktops →
`EditorLayer::dropFiles`) go into the folder under the point — a folder cell of the grid, a
folder row of a tree, the folder of a file under it — or into the folder the Content Browser
shows; File → Import Files and the menu of the background of the browser choose them in the
dialog of the system (`SystemTools::openFilesDialog`). A copy keeps its name or takes a free one
("bark 2.png"; a shader keeps the pair of its name, "water 2.vert.hlsl"); a dropped folder comes
with what is in it but the sidecars (the ids of another project: the copies are new assets) and
the hidden files; a file of the project itself is not copied again. The scan registers them
(`rescanProject`), the first is shown in its folder and they are selected
(`AssetActions::contentDidRequestImportFiles`). An agent drops through the `pointer` tool
(action `drop` with `files`), the same path.

The Content Browser is a drag source (`ContentBrowserView`, the grid and the list). A registered file is
dragged as `asset.<kind>` with its id — a selection of several kinds as `asset`. A folder is
dragged as what it holds: `folder` with the ids of every asset in it and under it, in the order
the browser shows names (`nameLess`: the case does not matter, a run of digits is a number). The
type of a folder is its own on purpose: a target has to ask for many assets to get them (a list
field of a script), and a well or the viewport, which take `asset.<kind>`, do not react to a
folder. The selection of the browser is its own (`Selection::assets`, apart from the entities of
the world): a click on a file selects it there and leaves the inspector of the world tab as it
is, so a selection of several assets is dragged into a field of the entity it shows. A
structural edit of the form — a script added, a row of a list — builds the inspector again
(`EditorController::refreshInspector`).

What is dragged within the browser onto a folder — a folder cell of the grid, a folder row of
either tree, a crumb of the path — moves there; the folder under the pointer wears the drop
border meanwhile (`setDropHighlightItem` of `CollectionView` and `TreeView`).
F2 (Rename in the menu) renames any file of an asset and any folder but Assets itself; the
extension stays. Both are one operation of the registry (`AssetHandlerEditor::movePath`): every
file of an asset takes the new name — the pair of a shader as a pair, whichever of the two was
named — and its sidecar goes along, so the id stays and whatever refers to the asset (a
material, a world, a field of a script) still finds it; a folder moves as one move of the system
and the assets under it follow. The files derived from the old path — the cooked texture, the
compiled shader — go and are made again when needed. A glTF that names files beside it (its
buffers, its pictures) moves only with its folder: alone it would lose them; renamed in place it
keeps them. An open world follows its file — its tab takes the name — and so does the start
world of `project.json` (`FileDocuments::fileMoved`): written at once, or with the next Save
when the settings have an edit of their own that is not saved. After a move the selection stays
on the moved assets; the icons stay in the folder they show and the moved cells leave it (Finder,
Unity), the list opens the folder they went into (VS Code).

A click on a file selects it; a double click opens its document
(`ContentBrowserOutput::contentDidRequestOpen` → `EditorController::openAsset`): a `.world` in a
world tab (`WorldTabs::open`; a world that is open only comes forward), an asset
with a form in a tab of its own (`EditorTabs::openAsset`), a file without a form in the external
editor. There are no preview tabs: a tab is a document that was asked for. A world tab is
dragged to another place of its bar, not to another dock (`TabDrag::WithinBar`): what a world
tab shows lives in the center. The documents of `EditorExtensions::documentTypes` (the Plugins
tab; modules may add theirs) open from the "+" of any dock — in that dock — and from the menu
bar — in the dock of the type —, one instance per type, and are restored with the layout, as the
asset tabs are.

**The Settings window.** The editor settings, the project settings and the keymap are not tabs:
they are the pages of one window over the main one (`SettingsWindowView`, `UI/SettingsWindow`),
so the scene stays in view behind what is being set. It is a second native window: a modal
window of Fern (`WindowType::Modal` — on macOS a child of the main window: above it, moving and
going with it, not blocking it) with a UI tree of its own — `EditorUI::openAuxiliaryWindow`
gives it a `PandaUI::Context` over the renderer, the fonts and the theme of the chrome, drawn
into the graphics context of that window through a Miren view of its own (a pass of the frame
with that context for a target); the events of Fern carry their window, and each context
takes its own. The host puts the content of every window of the editor — the main one with the
editor or the start screen, the second one — into a frame one point wide, of the color of the
lines between the panels (`framed` in `EditorUI.cpp`): a window has the color of what is behind
it and would not be told from it. `Editor::SettingsWindow` (`UI/SettingsWindow`) builds the content and owns the
three documents while the window is open (`show(page)`); the window is closed by its button, by
Escape and with the project. The project settings page is the document of `project.json` (its
own undo stack, dirty until saved): a footer with Save and Revert appears while it has unsaved
changes, and while the window has the keyboard Save and Undo of the menu mean the document of
its page (`SettingsWindow::focusedDocument`, asked by the coordinator's `activeDocument`). Closing the window keeps unsaved project settings unsaved — Save All and
the question at exit still cover them. The second window shows one thing at a time: the Settings
or the export of the game (`UI/ExportWindow`; "Editor: builds of the project"). `EditorController`
owns both and opens one in the place of the other (`replaceAuxiliaryWindow`) — from a tick of
the main window, never from inside a click or a key of the window that goes, whose tree the
closing destroys. At exit the renderer gets through the frames in flight before the window is
disposed (`EditorUI::shutdown`): a frame drawn into a window that is gone leaves the render
thread waiting for a drawable forever. The menu follows Zed: File → Settings holds Open
Settings (Cmd+,), Open Project Settings and Open Keymap — the pages — and Open Settings File /
Open Project Settings File / Open Keymap File, which open `settings.json`,
`.Panda/project.json` and `keymap.json` in the external editor (the editor has no text editor
of its own; a file never written is written first). The Window menu shows and hides the parts
of the window — Files (⌘0), Hierarchy (⌥⌘1), Inspector (⌥⌘0), Bottom Panel (⌘J), Right Panel
(⌥⌘J) — switches the
middle of the world tab (World, Game) and opens the Plugins tab. Undo/redo go to the document of
the tab with the focus — the tree, the World view and the inspector of a world tab mean that
world; a side dock
without a document (the Content Browser) means the world in front; a viewport editing session
(the terrain brush) means the document of its asset.

Limits: an asset tab shows one asset. With several entities selected the inspector shows the
primary entity, marks the fields that differ as "mixed" and applies an
edit to all selected entities. The entities of the world and the assets of the browser are
selected apart: one does not take the other's place.

#### The World view and the Game

Two viewports over one world (`PandaEditor/src/Viewport/EditorViewports.hpp`), the model of
Unity's Scene and Game views — both in the middle of the world tab, one at a time
(`WorldEditorView::showGame`): the switch **World | Game** of the toolbar goes from one to the
other, Play shows the Game, Stop the World view. The game plays in the tab of its world, so the
tree and the inspector show the playing copy while it runs (Unreal plays in the viewport of its
level the same way). The editor has no "scene": the document is a world, and the left side of
the switch is that world as the editor shows it. In the code the two are `ViewportKind::Scene`
(`SceneViewport`, `ViewportPanelView`) and `ViewportKind::Game`; what a user and a tool see is
`World` (`screenshot` with `view: "world"`, `viewport/world` of the `ui` tool).

- **The panels around the middle belong to what it shows** (`EditorController::showView`). The
  docks of the window and the two columns of the tab — the files, the tree, the inspector, the
  bottom panel — are shown and hidden by the same buttons and keys in both views, and each view
  keeps the set it was left with: the game may have the whole window while the world keeps its
  tree and its inspector, and Play and Stop go from one to the other with no panel to hide or to
  bring back (Unity's Maximize on Play, without the option: what is hidden around the Game is
  what the next Play hides; a field watched in the inspector while the game runs stays there the
  same way). The Game has a set of its own once it differs from the World view's; until then it
  shows with what is open. Both are in the layout of the session (`DockLayoutState::gamePanels`
  beside the flags of the World view). The output of a build Play waits for is not a panel the
  user asked for: it comes for the build and goes when the build has made the game
  (`showBuildBeforePlay` / `buildBeforePlayEnded`); a failed build leaves it, with the errors.
  Behind a maximized zone it does not come at all — the zone stays what the user made it, the
  strip says "Building the scripts…" in the place of its numbers while Play waits
  (`EditorLayer::isWaitingToPlay`), and only a failed build brings the panel forward.
- **World** — the editor's view of the active world through the editor camera: selection and its
  outline, picking, the gizmo, the grid, helper icons and lines, the tools of the editor parts.
  The outline is made in two steps: the selected entities, each with everything under it (a
  model is an entity per node and its root has no geometry of its own), are drawn as a
  silhouette into a mask of the pixel size of the frame (`EditorWorldPasses::renderSelectionOverlay`,
  `RenderingMode::GEOMETRY_ONLY`: no depth, both sides — what stands in front does not cut the
  outline, the selection is found behind a wall); the composite of the viewport
  (`ViewportComposite`, `selection_highlight.frag`) draws the band just outside the silhouette,
  two points wide on any display (`EditorPassTargets::outlineStep`). The object itself is not
  tinted. With nothing selected, and in the Game, the composite passes the frame through
  untouched.
  The grid marks the plane y = 0 and is drawn a little under it (two thousandths of the camera
  height: a floor modelled at y = 0 covers it instead of flickering through it); the grid, the
  helper icons, the postprocessing and the wireframe are display options of the viewport
  (`EditorViewportSettings`, the `viewport` section of the editor settings).
  It is the viewport in the tab of the active world ("The document model" above). In EDIT it
  shows the editing world; in PLAY the playing copy, as it runs (what a separate Simulate mode
  used to do: Simulate is gone, the World view during Play is it).
- **Game** — the frame of the game: the main camera, the game PandaUI on top (`GameUI` draws
  its main window into the output of the Game, after the frame of the game is composed there),
  the input of the game (`Panda::Input` and the game UI get the game's events while the Game
  renders; `Input`'s viewport frame is always the Game surface's). No editor layer ever lands in
  it. In EDIT it is a still view of the main camera over the editing world; a world without a
  main camera is shown through the editor camera, on the stage of that camera
  (`context/instances.md`, "The stage"), with a note over the top of the frame
  (`GameViewportView::setMessage`: the frame is not the picture of a game) — a part made to be
  placed in other worlds plays as it is seen while it is made.
- **One world render per frame: the viewport the tab shows, while it is on screen.** The World
  view and the Game are never on screen together, and the world is drawn once, through one
  `WorldView` (`EditorViewports`) sized to the viewport that is *live*: the one the middle of the
  world tab shows. Each surface owns its output (`ViewportSurface`: the composite of the frame
  is a view over the output of the live one) and keeps its last frame for the moment it shows
  again. While the World view is shown in PLAY the game goes on — it is simulated, its UI is
  updated — only its picture is not drawn. Behind the tab of another document (a material)
  nobody looks at the world: it is **not drawn at all** (`EditorViewports::isOnScreen`) — the
  game still runs — and the counters of the frame are zero. Two live cameras would mean a second view of the world — its targets and passes, a
  second fit of the camera-dependent state (CSM, exposure, terrain LOD, the occlusion window) —
  every frame, for a picture the user is not working with: not done.
- The editor edits or plays (`EditorLayer::play` / `stop`); Play shows the Game in the world tab
  and gives it the focus, Stop shows the World view. Edits made in PLAY land in the playing copy
  and are discarded on Stop: the switch changes where one looks, not what survives.
- **`Panda::Input` is the game's input, and only the game's.** `EditorLayer::onEvent` gives
  every input event either to the game or to the editor chrome, never to both, and marks the
  editor's as handled so `Application` feeds `Input` nothing of them. In Play, while the Game
  is on screen, the game's are the pointer where the Game surface is what lies under it — a menu,
  a popup or a dialog of the editor over the frame takes its own clicks
  (`EditorController::isGameUnderPointer`, the hit test of the UI, not the rectangle of the
  surface) — and the keys while that surface has the focus (`PlaySession::ownsEvent`; a button's
  release goes where its press went, so a drag may cross the surface edge either way); the game
  UI sees them first, then `Input`. A click on the game focuses it. The game *has* the input
  (`Input::setFocused`, `PlaySession::updateInput`) while the Game is on screen and has the
  focus, the window is focused and no modal is up: a
  transition is the scripts' `onApplicationFocus`, the loss releases what the game held
  (`Input::releaseAll`) and the cursor lock (it locks again on focus — `setCursorLocked` is ignored
  while the game has no focus). **A locked cursor is the game's alone**: it points at nothing, so
  the mouse does not go to the game UI (`GameUI::handleEvent` — a press is not a click on the view
  that lies where the cursor was locked) and is the game's wherever the cursor is said to be
  (`PlaySession::ownsEvent`: the lock moves it to the middle of the window, which may lie outside
  the Game surface). A game with a locked cursor frees it itself — for its menu — and loses it
  with the focus of the window.
- **The editor's 3D input lives in the surface of the World view** (`ViewportView`, a PandaUI view), not in
  `Panda::Input`: it collects the flight of the editor camera (WASD while it has the focus, a
  right-button drag or a trackpad gesture rotate, the wheel zooms) and the pointer, and the
  engine takes them once a frame (`takeNavigation` → `CameraController::Navigation` →
  `EditorViewports::beginFrame`; `takePointer` → the gizmo's `InputState` and
  `ViewportToolFrame::pointerPosition` / `pointerDown` of the tools). The camera therefore reads
  no input of its own, and the editor keeps no flags about whose input it is.
- **The editor camera is controlled in one of two ways** (`CameraController::setOrbiting`), the
  two every editor has. *Flying*, the default: a turn turns the camera where it stands and the
  wheel moves it by a fixed step — a camera that walks through a level. *Orbiting*: a turn
  takes the camera round a pivot, which keeps its place in the frame (a thing that is not in
  the middle does not jump into it), and the wheel goes a part of the way to the pivot per
  notch — a camera that looks at a thing from every side. The pivot is the middle of the box
  around the selection (`selectionSphere`, what Focus Selection frames) while that
  middle is in the frame (`SelectionPivot`) — found when a gesture begins and again when the selection changes or
  moves, not every frame of it. With nothing selected, or a selection the camera does not see
  (chosen in the tree, left behind: the camera would swing round a point nobody looks at), it
  is the point the camera looks at, as far away as the thing it last framed
  or went round. The keys fly in both. **Alt makes a turn the other way of the two while it is
  held, and Alt with the left button goes round the pivot in either** — what Unity, Unreal and
  Maya do, so the hand needs no setting for one look from the side. (On Windows an Alt released
  alone goes to the menu of the window; one that was held for a press of the mouse or a turn of
  the wheel does not — `Win32_Window` refuses that `SC_KEYMENU` — so the keyboard stays in the
  viewport after the gesture.) The way is the button next
  to Home in the bar of the viewport (it swaps its icon like the space of the gizmo; id
  `cameraWay`) and the command `camera.toggleOrbit`; it stays with the world like the place of
  the camera (`EditorCameraSettings::orbit`, in the session): a level is flown through, a part
  is looked at from every side. A world shown for the first time is flown in.
  The pointer carries the primary key (`ScenePointer::snap`: ⌘ on macOS, Ctrl elsewhere): while
  it is held a drag of the gizmo goes by steps counted from where the drag began — Unity's
  increment snap — 0.25 m, 15° and a tenth of the scale by default (`snapMove`, `snapRotate`,
  `snapScale` of the `viewport` section of the editor settings; `Gizmos::setSteps`). The
  tooltips of the three tools name their keys from the keymap and that key.
- `EditorLayer` keeps the worlds, `PlaySession` the game that plays; `EditorViewports` owns the view of the world
  (`WorldView`: the HDR frame and its look), the targets of the editor passes (`EditorPassTargets`:
  the selection mask, the id buffer), the surfaces, the editor camera, the gizmo and the
  selection (`SceneViewport`), the grid and the helpers, and renders the frame of the live
  viewport: `beginFrame` (the camera of the frame) → `World::update` (the simulation, in Play) →
  `render` (the world through the view, the editor passes of the World view, the look of the
  main camera, the composite into the output).

#### Asset previews

Code: `PandaEditor/src/Preview/` (`AssetPreviews`, `PreviewStage`, `PreviewRenderer`,
`AssetPreview`), the view — `UI/Documents/AssetPreviewView`.

- **A preview is a little world.** A material and a model are shown the same way: a
  `PreviewStage` — a `World` of its own with the asset in it and a studio light (a plain daylight
  map as the environment, a key light, a little fill) — drawn through a `WorldView`, as the world
  of a viewport is. A material stands there as an entity with a primitive (`PrimitiveMeshComponent`:
  a sphere, a cube, a cylinder, a capsule, a plane); a model as the scene of its file
  (`addGltfSceneToWorld`, the same call that puts it into a scene). So a preview shows what a
  scene would — the same materials, node transforms and blended surfaces, the passes of the
  modules — and whatever a world learns to show later (a skeleton in motion) needs no preview
  code of its own. Nothing is simulated on a stage, and it keeps shadows, the occlusion
  volume, the screen occlusion and the fog off: a picture of an asset, not of a place — its
  frame is the scene pass and the Tonemap. A material on a
  shader of a module that reads its vertices its own way (`EditorExtensions::materialPreviews`)
  gets the primitive in those vertices as a runtime mesh of the stage, and the placeholder
  inputs of the rule as inputs of the view.
- **The camera orbits** (`PreviewOrbit`: yaw, pitch — the angles of the viewport camera — and a
  zoom): it looks at the middle of what stands on the stage from a distance that fits its bounds
  into the frame (`RenderSystem::MeshList::bounds`, the list every pass of a world culls from).
- **The large preview of a form is a lease**: `AssetPreviews::lease(assetId)` returns
  `shared_ptr<AssetPreview>`, the form holds it (`AssetPreviewView`, one per asset tab) and
  talks to the renderer through it — it sets what it wants (`requested` every tick while on
  screen, the size in pixels, the orbit, the shape), the renderer fills in the texture. Every
  lease has a stage and a display texture of its own; the target follows the size the view shows
  it at, like a viewport (the stage is drawn at twice that size and brought down by the Tonemap
  pass in linear light: smooth edges without an antialiasing pass). When the form is rebound or closed
  the lease is released and the resources go a frame later. A texture is its own picture: the
  lease pins it and, for an sRGB format (RGBA8 or BC7), shows a display copy made by a blit.
- **The view is a little viewport** (`AssetPreviewView`): a two-finger swipe of the trackpad or
  a drag with a mouse button orbits, the wheel or a pinch zooms, a double click returns to the
  first view; a material has the menu of primitives in the corner. The gestures are the World view's:
  the same angles, so the same hand turns both. A swipe belongs to the view it began over
  (`Context::handleScroll`): a form scrolling a preview under the fingers does not start
  turning it.
- **Thumbnails** (the Content Browser, the asset fields) are one frame of a stage: the queue is
  served one a frame on a stage of the manager, which lets go of the asset on the next frame —
  a model with its textures is not kept loaded for the sake of a picture. A thumbnail of a
  texture is a blit into a square. `AssetPreviews::hasPreview(type)` says which kinds have a
  picture of their own (a material, a model, a texture); the rest keep the icon of their kind.
  `invalidate(assetId)` redraws the thumbnail into the same texture and sets the open previews
  up again (a reimport, other import settings).
- **A stage is drawn through a view of the renderer** (`PreviewRenderer`): a `WorldView` of
  twice the size of the picture — the same HDR frame a viewport has — whose Tonemap goes
  straight into the display texture and brings the picture down to its size, four samples a
  pixel. The renderer has one view for the preview of a form and one for the thumbnails (their
  sizes differ; a view has one frame a Miren frame), so everything is drawn from
  `AssetPreviews::update()`, before the chrome: the visible previews take turns, one a frame,
  and one thumbnail from the queue.
- The light of the studio map is baked once for the process (`EnvironmentLighting` shares the
  atlas of a map between the worlds lit by it), so a stage costs a world of a few entities and
  nothing else.

#### Dialogs

The primitives live in PandaUI (`Popup`, `Modal` / `Dialog`, `Context::modals()`; see "Overlays:
popup and modal" in `context/pandaui.md`). The rule for choosing one in the editor:

- **Popover** (`PandaEditor/src/UI/EditorDialogs.hpp`: `showNameDialog`, `showScriptPicker`,
  `showAssetPicker`): quick in-place input and pickers at the click point. The UI underneath
  stays live. A search field takes the first Escape for itself — it clears what was typed
  (`TextField::setClearsOnEscape`) — and an empty one lets the key through: the picker or the
  palette closes, a panel gives the keyboard back to its list. Every search field of the editor
  is set so (the pickers and the palettes, the Hierarchy, the Content Browser, the Keymap, the
  Plugins, a long combobox). A searched list keeps its size while it is filtered, so the field
  does not move under the typing. The shader of a material is a field like the other asset fields
  (`AssetWell`): a drop from the Content Browser, the picker — the shaders built into the engine
  first (`EditorHost::isBuiltinAsset`: Unlit, Lit, PBR, the modules'; a name and no file, so a
  click on one opens the picker instead of revealing it), then those of the project —, and no
  clearing (`AssetWell::setRequired`): a material always has a shader. The shader is a part of the
  material document like its fields — the `"shader"` of its `.mat` (a file without it is PBR) —,
  changed in memory and written on Save; a change takes the fields of the new shader and keeps the
  values not saved yet (`AssetDocuments::setMaterialShader`), and is a step of the history of the
  material (`SetMaterialShaderCommand`): undo gives back the old shader and the values its fields
  had.
- **Modal**: confirmations (`showConfirmDialog`; a destructive action gets a button in the danger
  color), About, and FORMS of one-off operations with parameters. Domain forms live in the editor
  part of their module (the first one is `TerrainDialogs` in `Modules/Terrain/editor`): a
  `show...Dialog(context, ..., onResult)` function only collects the input and returns it through
  the callback, and the form that called it applies the edit (a command pushed to the undo stack
  of the document through `EditorHost`). The rule for inspector forms: an operation with
  parameters and an "apply" button is a dialog, not a nested form inside a section.
- The confirmation of a destructive action belongs to the part that performs it
  (`AssetActions::contentDidRequestDelete`). A panel only sends the intention.
- Modality is complete: under a modal both the PandaUI accelerators (the overlay) and the commands
  of the native menu are silent (`EditorMenuBar::handleEvent(event, modalPresented)`; only Exit
  passes). The form of a dialog is built from the state at the moment it opened, and an Undo or a
  Save underneath would desynchronize it.
- A native blocking dialog (`SystemTools::showSaveChangesDialog`) is used only where the answer
  is needed synchronously in the middle of closing a tab or the application. It runs on the main
  thread and returns Save / Don't Save / Cancel: NSAlert on macOS, MessageBox on Windows, GTK3 on
  Linux. The Linux editor depends on GTK3 even with portal file dialogs; initialization failure,
  Escape and window close return Cancel, so closing can proceed only after an explicit choice.
- A form must not be destroyed from the callback of its own control: the rebuild is deferred
  (`Context::postDeferred`; `AssetEditorView` rebuilds through it with a lifetime token of the
  view, which is what `AssetEditorContext::rebuild` of the Kit does).
- **Commands.** Everything the user can ask of the editor by a key, a menu item or by name is
  a command of one registry, `Editor::Commands` (`UI/Commands.hpp`), owned by the application
  layer: a stable id (`entity.duplicate`), the group and the name the palette shows, a scope
  and a handler that answers whether it did something. A command is registered where its
  action lives: the layer registers the commands of the application and the project
  (`EditorLayer::registerCommands`: the project and its windows, Save All, the
  builds and the export, the settings files, the updates), the coordinator those of the
  workspace (`EditorController::registerCommands`: Save, Undo and Redo of the tab in focus, the
  settings pages, the tabs and the panels, the entity commands, the tools of the gizmo, Play
  and Stop, the camera, the palettes) — these do not apply without an open project. The menu
  bar is built from command ids and has no handlers of its own; the lists that change with the
  project (File → New, the recent projects) are the only items that are not commands.
- **The keys live in one place.** No command, menu, tooltip or view names a key. The default
  chord of every command is a row of `UI/DefaultKeymap.cpp` — a table of command ids and chords
  in the text of the keymap file (`primary-shift-p`, `f5`; `primary` is ⌘ on macOS and Ctrl
  elsewhere), several rows of a command being its alternatives. The user's changes are
  `keymap.json` next to the editor's `settings.json`: an object of command id → array of
  chords, only what differs from the defaults, an empty array to unbind; entries of commands
  this build does not know are kept. Menus and tooltips ask the registry (`chord`, `hint`) and
  are rebuilt when the keymap changes (`addKeymapListener`). What stays in a view is what is
  not a command: text editing, the navigation inside a list, the held flight keys of the
  viewport camera. The Keymap page of the Settings window (`KeymapDocument`) lists the
  commands with their keys, where the key works and whether the binding is the user's; a
  double click records a chord (`ChordRecorder`), shows what else the chord runs, and writes
  the file at once. A chord of the menu bar never reaches the UI — the system gives it to the
  menu — so while a chord is recorded the menu reports the command instead of running it
  (`Commands::setCapture`).
- **Where a key works.** A key no view used reaches the registry through
  `Context::setUnhandledKeyDownHandler` — never while a text field has the focus or an overlay
  is open. A command of `CommandScope::World` (the entity commands) runs by its key only while
  the world has the keyboard — the surface of the World view or the Hierarchy (`worldHasKeyboard`); with
  the focus in the Content Browser or nowhere the same keys are not theirs. The palette, a menu
  and the MCP server run a command by id whatever has the keyboard. Two commands on one chord
  are allowed: the first whose handler applies takes the key. A selection that opens a tab
  does not take the keyboard away: `DockManager::rebuild` puts the tabs back and returns the
  focus to the view that had it.
- **The command palette** (`palette.show`, `showCommandPalette`) lists every command of the
  registry by name with its keys, and the lists of the menu bar (`EditorMenuBar::dynamicItems`).
  A new command is in the palette, in the Keymap and in the `command` tool of the MCP server
  without more code.
- **An edit of the world is a command of its history**, the name of an entity included
  (`EntityActions::rename` commits the tag component) and a drop onto the root of the Hierarchy
  (`HierarchyCommand` with no parent): what the user did, Undo takes back. When the world
  changes under the form — undo, redo, a pasted or reset component — the inspector reads the
  selected entities again (`EditorController::refreshInspector`, from `refreshFromWorld`); an edit
  made in the form does not go that way, since a rebuild would take the field from under the
  caret.
- **A component has a text form** — the object a world file holds for it,
  `{"pointLightComponent": {...}}` (`WorldMapper::saveComponent` / `loadComponent`, by the type
  registry of the engine, so a module's component has it too). The menu of a component section
  is built on it: Copy Values puts the text on the clipboard, Paste Values and Reset write it
  into the component of every target as one undoable edit (Kit: `componentText`,
  `commitComponentText`, `resetComponent`). The clipboard outlives Stop, so this is also how
  values tuned in a playing world reach the world being edited. A decoder ADDS an optional
  component, so a paste removes the one that is there first; the types every entity has from
  its creation (`ComponentType::builtin`: the name, the transform, the hierarchy, the scripts)
  are written in place.
- **An asset tab holds its asset.** The editor frees every asset nobody references at the end
  of a frame (`EditorLayer::onUpdate`: `cleanup`). An open tab is a reference
  (`AssetHandlerEditor::setAssetOpenedInTab`): without it a material no entity uses was read
  from its file again for every frame of its preview, and an edit made in its tab was gone with
  the frame.
- **The Output panel is for what the user has to know.** A line of `LOG_*_EDITOR` is written
  as a sentence that names the file and, for an error, says what to do; a successful load of an
  asset is not news (`LOG_TRACE` on the console). The editor log is the only source of the
  panel: the editor itself, a package and the engine write the same macros, so a line the user
  reads is also a line of `Foundation::LogHistory` (the `logs` tool of the MCP server) — nothing
  is pushed into the panel past the log, and one event is reported once, by the code that did
  the work (an asset made is named by `AssetDocuments`, not again by the controller that asked).
  The panel is created with the chrome, after a
  project given on the command line (or the last one) has opened: it starts from the editor
  lines of `Foundation::LogHistory`, so what the opening of the project reported is the first
  thing it shows.
- **A button always does something.** Play is enabled whenever the world is edited.
- **Play plays the scripts as they are written.** When they were never built (a new project, a
  fresh clone: no error at open, one line of the log says that Play builds them), when a source
  of the scripts (`src/`, their `CMakeLists.txt`) or the SDK they are built against (its script
  library, the Bamboo headers: an update of the editor, a build of the engine — the embedded SDK
  keeps the times of what did not change, `cmake/sync_panda_sdk.cmake`) was written after the
  library was built (`ProjectLoader::isScriptsBuildBehind`), or another version of the editor
  built it (`ProjectBuilds::isScriptsBuildBehind`; "Editor: builds of the project"), Play — the
  toolbar, F5, the `play` tool — builds them first and the game starts when the build is done, as
  an IDE builds before it runs (`EditorLayer::buildBeforePlay`); a build of the scripts that runs
  already is waited for; the CMake panel shows the build. A build that fails starts nothing: the
  user is asked whether the last build will do (Play Last Build, what Visual Studio asks), when
  there is one, an agent gets the error with the log.
- **Where Play starts.** Play is one button with a menu next to it (the chevron of the capsule,
  id `playFrom`; Visual Studio's and Xcode's run button): **Play This World** — a copy of the
  world on screen, the default — and **Play from Start World** — a copy of the start world of
  the project, the game the export builds (`PlayFrom`; `EditorLayer::play(PlayFrom)`). Picking
  an item starts the game there and is remembered (`ProjectSession::playStartWorld`): the button,
  F5 and `world.play` repeat the pick, the tick of the menu and the tooltip of the button say
  which; `world.playWorld` and `world.playStartWorld` are the two items as commands. The game of
  the start world plays **in the tab that was on screen** — no tab opens or comes in front: the
  tree and the inspector show the playing copy, the tab keeps its own world, selection and camera
  aside and gets them back with Stop, as it does for its own world. The start world is played as
  the editor holds it (its open document with the unsaved edits, else its file); while it is
  the world on screen the two items are the same Play. A project whose start world is missing
  says so and offers to play the world on screen. **A world placed in the world of the game
  follows its file** (`context/instances.md`): Play names in the log the open worlds placed in
  it whose unsaved edits the game therefore does not show.
- **The start screen** lists the recent projects in a scroll (any number fits the window) and
  marks a project whose folder is gone instead of failing on the click.

## World: registry owner and frame orchestrator

`World` owns the entity registry and defines the order of the frame; the work is done by the
systems in `Panda/include/Panda/GameLogic/Systems/`. `World` and `Entity` contain no
`#ifdef PND_EDITOR`.

Replacing the mapper with component reflection was rejected: the conversions done on save are
meaningful, so `WorldMapper` (`Panda/include/Panda/Serialization/WorldMapper.hpp`) stays. The
"world file round trip" smoke test in `PandaSmoke` guards the symmetry of the mapper. The mapper
walks the registries (`context/plugins.md`): an entity is written as keys named after its
component types (`Extensions::components`), and contribution settings are top-level keys
(`Extensions::settings`, written and read by `SettingsMapper`; the core's `lighting`,
`graphics` and `wind` are sections like the modules'). Foreign keys survive load and save.

### The process, the project and the worlds

Three rules fix what is global and what is not.

- **A process is one project and one game.** The registries (`Extensions`), the loaded modules,
  the script bundle and the asset handler are process-wide. A module cannot be unloaded from a
  process, the game code runs inside it (Play), and a runtime has exactly one project. The
  editor process is set up like the runtime's, so another project opens in another process
  (File → New Window), never in the same one: a project sees only the modules it enabled, and
  a crash of one game does not take another project down.
- **A world is an object.** `World` owns its entities, its settings, the state of its systems
  (the context) and its undo history. Any number of worlds may be alive at once: the edited
  world, the playing copy, the scratch world of a clipboard fragment, the stage of a preview. A
  function works on the world it was given; nothing asks for "the current world".
- **A world does not draw itself: a view does.** How a world looks from a camera — the passes
  of a frame, their targets and what they keep between frames — belongs to a `WorldView`
  (`Panda/Renderer/WorldView.hpp`): the HDR targets of the scene, the renderers of the passes,
  the lighting fitted to the camera (`LightingSystem`: the shadow cascades, the tiles of the
  lamps, the light of the environment, the occlusion volume, the ambient occlusion of the last
  frame), the meshes of the frame and the pipeline that develops the frame for the display.
  The game has one view; the editor one for its viewports and one for each kind of preview.
  Any world is drawn through a view, one frame after another, and any number of views draw in
  one Miren frame — each makes its own passes ("Frame" below).
- **One world runs at a time.** Running (`World::startRunning` … `finishRunning`) is the
  simulation of the game, and a process has one. The world registers itself as
  `GameContext::getRunningWorld()` (there is no setter; a second start asserts), and that is the
  world the script bundle and the script hosts of the modules address (`resolveScriptEntity`).
  A script therefore never names a world: `WorldAPI::findByTag` searches the world the script
  runs in. Only the running world talks to the script bundle: an entity destroyed in another
  world does not reach the script instances, though the worlds may hold entities with the same
  ids (the playing copy has the ids of the edited world, a copied `.world` file the ids of its
  source). A game made of several world files loads their entities into the running world (the
  fragment reader of `WorldMapper` and `World::importEntity` are the mechanism; see "Open
  items"); it does not run a second world.

What follows from the rules:

- What a frame of a world draws is drawn with the state of that world: `WorldView::render`
  applies the world's wind to `SceneWind` when the frame begins, and the lighting is collected
  from the world it is given.
- The entities of the editor's selection (`Editor::selection()`) are of one world, the one the
  editor shows: `Selection::setWorld` on a switch between the edited world and the playing copy
  (the same ids: the selection moves with them); another world in front deselects them first —
  ids repeat between worlds.

### Frame

- **The loop of a desktop application** (`Application::loop`; iOS takes its frames from the
  display, `Fern::setFrameCallback`) makes a frame every 1/`maximumFps` at most: the thread
  sleeps till a moment before the frame is due and the display's synchronization in
  `Miren::frame` keeps the pace — it used to spin on the clock, a core busy for nothing where the
  display does not hold the frame. An application with nothing going on that nobody looks at
  asks for rest (`setRestInterval`): the next frame comes after the interval, or at once when an
  event of a window comes first (`Fern::waitEvents` — a wait the system cuts short for its own
  reasons is made again, so only an event of a window wakes the frame). `deliveredCompletions`
  says whether the background jobs handed results to the main thread in the last frame. The
  editor rests behind another application (`EditorLayer::updatePace`: not in front, not playing,
  no build, no delivering job, no MCP request for two seconds) at ten frames a second — 3 % of a
  core where the display's 120 took a half in a debug build — and draws every frame in front,
  where materials that move with time have to move smoothly. `PandaSmoke` ("a wait for events")
  holds the wait on the three desktops.
- A frame is two calls: the world is simulated, then a view draws it.
- **`World::update(deltaTime)` is the simulation**, and only that. It takes the game time of the
  frame (the real time, capped) and runs the frame phases over the world systems (`FramePhase`,
  `context/plugins.md`): `PreFixed`; `Fixed` once per physics step (`physics` opens the step, the
  scripts' `fixedUpdate`, `physics.step` with its contact events); `PostPhysics` (the body poses
  interpolated for the frame); `Update` (the modules, then the scripts); `PostUpdate` (the
  scripts' `lateUpdate`), all with the same game time (`context/physics.md`). The scripts are a
  world system of the core (`CoreWorldSystems`), the physics the two systems of the Physics
  module; `World` only runs the phases and keeps the fixed-step clock. It is called for a world
  that runs: the runtime every frame, the editor in Play.
- **`WorldView::render(world, camera)` is the picture.** The camera of the frame is a
  `ViewCamera` — the matrices of the editor camera, or `ViewCamera::main(world, …)`, asked AFTER
  the simulation, because scripts move the camera in the same frame. The view reads the meshes
  of the world once (`RenderSystem::MeshList`), fits the light to the camera
  (`LightingSystem::update`), and makes the passes of the frame in the order they run: the
  shadow passes (the cascades of the sun, the tiles of the lamps), then the scene into its HDR
  targets. The world itself is walked for the scene first and for the depth passes after it:
  the scene traversal is where a world system that follows the camera moves its state (the LOD
  of a terrain, the blocks of its flora), and the depth passes draw the same geometry. `WorldView::develop` / `developInto` is the look of the frame — fog, auto exposure,
  bloom, the postprocessing chain of the camera, the Tonemap (`PostprocessingPipeline`, owned by
  the view) — into a texture of the view (the editor: the composite reads it) or into a target
  of the caller (the runtime: the screen; a preview: its display texture). Callers: the runtime
  (`RuntimeLayer`: update → render → developInto the screen → the game UI), the editor
  (`EditorViewports`, "The World view and the Game" above), the previews (`PreviewRenderer`).
- **A Miren frame is a list of views (passes) in the order they were made.** `Miren::addView`
  describes a pass — its target, viewport and what entering it clears — and answers with an id
  for the draws and the view inputs of this frame; the views are executed in the order they
  were added, so whoever draws what another pass reads makes its view first. A view that names
  no viewport covers its target in every API, whatever the view before it drew into. There is
  no table of view ids and no limit of one world, one chain or one preview a frame: a pass is
  made where its draws are, by who owns its target. A view that got no draws is still entered
  when it clears something (an empty world is an empty frame, not the frame before it).
- `WorldView::renderPass(world, mode, view)` is an additional pass over the same frame (the
  editor: IDS picking). The selection overlay and picking live in
  `PandaEditor/src/Viewport/EditorWorldPasses.hpp`, with the targets of `EditorPassTargets`;
  `EditorViewports` calls them after `render`. Neither `World` nor `WorldView` knows about the
  selection. What the editor draws into the scene over the world (the grid, the helper icons)
  goes into the scene pass itself (`WorldView::sceneView`).
- A pass of the world only defines the order (`WorldView::submitWorld`): sky → sprites (not in
  the depth pass) → contribution systems (`Extensions::worldSystems`, `WorldSystem::submit`:
  terrain, particles) → meshes. Core geometry is submitted by `RenderSystem` (`Frustum`,
  `submitSky` / `submitSprites`, `MeshList`). The core knows nothing about terrain. What a
  system draws many times without entities — the trees of a terrain layer, the particles of an
  emitter of a world — is an `InstancedModel` (`Panda/Renderer/InstancedModel`): the meshes of
  an imported model or of a world, each at its place — the trees as streams of instance matrices
  (`context/instances.md`), the particles without a stream, each computed by the particle variant
  of the shader (`context/particles.md`). The sky of a frame is the main sky of the world, or — for a world
  without one — the stage sky of the view (`WorldView::setStageSky`: what the editor shows
  through its own camera); `LightingSystem::update` and `RenderSystem::submitSky` take it as
  given, and a sky that names no material is drawn with the default one
  (`RenderSystem::skyMaterialOf`). The scene
  blocks of the frame (`SceneBlocks`: the camera, the lights, the shadows, the environment,
  the wind) are assembled once (`Renderer3D::setLighting`) and given to the view of each pass
  that reads them when it begins.
- Frame lighting is `LightingSystem` (a member of `WorldView`): light sources from components,
  `CascadedShadowMap`, `LampShadowMap` and `OcclusionVolume` fitted to the camera and the sun,
  the screen position of the sun (`WorldView::sunScreen`). The occluders of the volume come from the contribution
  systems (`collectOccluders` / `occluderVersion`: the tree crowns of terrains). A system with
  per-entity runtime state (bodies) has the lifecycle hooks of `WorldSystem` (`start` / `stop`
  of the running world, `entityRemoved` / `entityRestored`, `componentsChanged`,
  `transformChanged`; `context/plugins.md`): the terrain creates its static bodies in the
  physics world of the Physics module after the `physics` system starts.
- Scripts are `ScriptSystem` (`syncWithManifest` / `instantiate` / `shutdown` / `start` /
  `update` / `lateUpdate` over the `ScriptListComponent` view). The entry point of the loader is
  `World::updateScriptsAndFields`.
- Systems walk the world through its public API: `getAllEntitiesWith`, `isValidEntt`,
  `entity(handle)`, `getWorldSpaceTransformMatrix`, `context<T>` / `findContext<T>` (the state of
  another system, the physics worlds included). They need no `friend`. A module with time-dependent state reads a clock itself: `WorldSystem::submit`
  receives no delta time, and `WorldSystem::update` runs only while simulating.

### Data and copies

- A world copy (`operator=`, used by Play) copies every pool of the registry without
  knowing the types (`registry.storage()` → `push(entity, value)`). `duplicateEntity` goes through
  `ComponentTypeRegistry` (the `duplicated` flag; `IdComponent` and `RelationshipComponent` have it
  `false`: a duplicate gets a new id and its children are rebuilt).
- **A copy of entities is one operation** (`World::copySubtree`) with three faces:
  `duplicateEntity` (next to the original), `importEntity` (from another world: a paste) and
  `instantiate` (from the template of a world asset: a new instance, every copy marked with
  `InstanceComponent`). A copy points at its own entities: a component type says which of its
  fields name entities (`ComponentType::entityRefs` — the scripts: fields of the type entity;
  the joints of the Physics module), and a reference between two copied entities is brought to
  the copies; one to an entity outside stays. The entities of an instance of a world get ids
  derived from the id of its root (`derivedEntityId`). In a running world the copy lives at
  once (`settle`): it takes its place first (`EntityPlacement`), then the systems get its
  entities (`entityRestored`) and its scripts are created and started
  (`ScriptSystem::instantiate` / `start` for the new entities). An id of an entity is free in
  the world and is not the id of an asset (`World::newEntityId`); `changeEntityId` gives an
  entity another id together with everything that names it. A new component is one line of
  type registration (`CoreComponentTypes.cpp` in the core, or the registration function of a
  module).
- **Copies without entities.** A system that places a world many times (the trees of a terrain
  layer) makes no entities: the kind of a component says what such a copy has
  (`ComponentType::copies` — kept as it is, given the copies, as the colliders and the emitter
  are, or left out, which the editor names); `context/instances.md`, "Copies that are not
  entities".
- **The main one of a kind.** A world has no settings: what it looks like is components of its
  entities. A world uses one camera, one sun, one sky, one wind and one season
  (`BaseComponents.hpp`): of each
  kind the component with `isMain` is the one it uses (`World::findMain<T>`), the others are
  spares — a sky of the night, the camera of a cutscene — until `World::setMain<T>(entity)` (a
  script: `SkyComponentAPI::setMain`, … — `entity_SetMain` of the ABI) makes one of them the main
  one and the others spares. The type of such a kind is registered with `mainComponentType<T>`
  (`ComponentType::isMain` / `setMain`), and nothing that adds to a world takes the place of what
  the world uses: a component made by name next to the main one is a spare, in a world without
  one the main one (the editor's Add Component the same way — `toggleComponentPresence`), and so
  is a **copy** that joins the world — a duplicate, a paste, an instance of a world
  (`World::joinAsSpares`, from `duplicateEntity` / `importEntity` / `instantiate`): the duplicate
  of the camera is a spare camera, a world with a camera placed in a world that has one brings a
  spare. Two main ones are therefore a mistake only a file can hold — a component is the main one
  unless its file says otherwise: the reader of a world names them in a warning
  (`WorldMapper`, `World::findMains`), the inspector marks the one that is not used, and which one
  the world uses is not a rule to count on (the order of its registry). A world without a main
  sky is lit by its lamps and its sun alone,
  against black (no ambient, no light of a sky, no fog); without a main sun it has no sunlight and
  no cascaded shadows; without a main wind it is calm (`World::wind`); without a main season it
  is summer (`World::season`); without a main camera the game looks through nothing. The look of the frame is the main components' (`LightingSystem`:
  the sun, the ambient and the environment of the sky; `PostprocessingFrameInputs`: the ambient
  occlusion of the camera, the fog of the sky; `WorldView::render`: the wind and the season), and
  what it may
  cost is the project's (`GameContext::getProjectSettings`: the maps of the shadows, the budget of
  the occlusion, the occlusion volume — a world where nothing occludes has none).
- The per-world state of systems lives in the world's `TypeContext`: `World::context<T>()`
  (creates the value on first access), `findContext<T>`, `eraseContext<T>`. It lives as long as
  the world and `clear()` does not touch it.
- Tombstones: `DeletedComponent` (an empty tag). An entity deleted by a command stays in the
  registry for the sake of undo and is invisible to the world (`isValidEntt`, `isValid`; the
  children of a deleted entity count as deleted). `AddRemoveEntitiesCommand` sets the tag through
  `Entity::setDeleted`; `needToDestroy` drives the real destruction when the command is evicted
  from the history. A tombstone stays in the `children` of its parent, so the save writes the
  live children only (`encodeRelationship`): a file used to list a child it did not contain, and
  the load crashed in `World::sort`. The load repairs what it reads (`World::repairHierarchy`,
  the parent field is the truth: unknown ids leave the lists, a cycle makes the entity a root)
  and warns. The runtime never sets the tag. In a running world (a deletion in the editor
  during Play) the tombstone also takes the bodies of the entity and of everything under it out
  of the simulation, and the undo brings them back (`World::deletionChanged`,
  `context/physics.md`).
- The change flag (`isChanged` / `setChanged`; every edit sets it through
  `Entity::setWorldChanged`), the structure version (`getStructureVersion`; grows when entities are
  created, deleted or reparented, and in `clear`) and the command history (`getCommandHistory`;
  one per world instance, so edits made in Play accumulate in the playing world and go away with
  it) are unconditional mechanisms of `World`. The editor reacts to the structure version
  (`EditorController::syncWorldStructure`: reload the tree of the world tab and drop invalid ids
  from the selection).
- Play runs on a copy, and nothing flows back from it: Stop discards what the
  simulation and the inspector changed there, and Save (Cmd+S) in any state writes the world
  being edited (`DocumentActions::saveWorld`). A value tuned in Play is carried over by hand after
  Stop.
- The hierarchy has one entry, `World::setParent(entity, parent, keepWorldTransform)`; a parent
  that is not valid makes a root. Everything that depends on a link is kept together there: both
  of its sides, the transform (the entity stays where it is in the world; or it keeps its
  transform as it is under the new parent, and then the bodies under it are rebuilt at their new
  place), the count of tracked entities by subtree (`context/physics.md`), the structure version
  and the change flag. The links live in `RelationshipComponent`, and only `World` can write them (the
  fields are private); `Entity` reads the hierarchy (`getParent`, `getChildEntities`,
  `isAncestorOf`). Destruction and `duplicateEntity` use the two halves of the same operation
  (`attach`, `detach`): a destroyed entity leaves its parent once and its subtree goes linked,
  a duplicate is built with the transforms of the source and attached next to it. Loading a
  world file and copying a world fill the registry as a whole, with both sides of every link,
  in a world that does not run.
- Destruction has one entry, `World::destroy`, and the world decides when. A world that does
  not run destroys at once (the editor, command eviction). A running world queues the request
  and carries it out between the callback passes of its frame (after `start`, after every
  `fixedUpdate` pass, after every physics step with its events, after `update` and after
  `lateUpdate`), so a pass over the scripts or a contact dispatch never walks a dead entity;
  until then the entity stays in the world as it was. An accepted request is never dropped:
  `finishRunning` carries out what is left, the requests of the scripts' `shutdown` included,
  before the world stops. The children go with the entity, and so do its bodies in the
  simulation.
- **The order of siblings is derived, not stored**: `World::orderedChildren(parent)` — the roots
  for parent 0 — gives the entities with children first, then by name, then by id. The
  Hierarchy shows that order and `WorldMapper` writes the file in it, an entity and then its
  subtree; nothing keeps an order up when an entity is added, renamed or moved. So the file
  depends on the world alone, not on how its entities lie in the registry: a world saved twice
  is the same text (a smoke check), and the Hierarchy is the same in Edit and in Play.
- The template of a new world (camera, sun, sprite, sky) is `fillStarterContent` in
  `PandaEditor/src/Project/Documents/FileDocuments.cpp` (`FileDocuments::newWorld`).

## Scripting, Bamboo and ABI

`Panda` is the engine-side script host, `PandaSDK` is the public API, and `Bamboo` is the SDK
namespace of user code. The user-facing pages are `PandaSDK/docs/start/script.md`
and `PandaSDK/docs/reference/scripts.md`.

A script project is built separately from the engine, against the SDK. In the editor it is a
shared library (the script bundle); `ScriptEngine::reload` loads a shadow copy of it, so the
original can be rebuilt while the editor is running. In an exported game the script sources are
compiled into the game executable and the runtime registers them with
`ScriptEngine::loadStatic(pandaLoadScriptBundle)` (`PandaRuntime/src/RuntimeLayer.cpp`,
`PandaEditor/resources/Templates/GameProject/Export/CMakeLists.txt`). Both paths use the same
entry point and the same function tables.

SDK build scripts select the host platform: Linux builds its native OpenGL package; macOS builds
macOS and the iOS simulator/device packages (Metal by default). The iOS builds use the host-built
MirenShaderTool. SDK archives stay in their platform/configuration build trees; packaging copies
them into `bin/PandaSDK/lib/<platform>`, so switching builds cannot reuse another tree's archive.

The headers of the package are two folders. `include/` — the engine and the SDK — are ordinary
include directories of whatever links the package, so a build follows a change of them: Xcode
leaves system headers out of what an object depends on, and an engine part of a module compiled
for an export against the headers of an older SDK would be linked with the libraries of a newer
one. `vendor/include/` — glm, EnTT, box2d, box3d, miniaudio — are system headers: their warnings
are not the game's (`PandaSDK/cmake/PandaRuntimeConfig.cmake.in`). The editor mirrors the package
into its bundle file by file (`cmake/sync_panda_sdk.cmake`): a header whose bytes did not change
keeps its time, and a build recompiles only what a changed header reaches.

### ABI

- The two sides talk through stable function tables
  (`Panda/include/Panda/ScriptEngine/ABI/ScriptApi.hpp`): `ScriptHostApi` (what the engine gives to
  the SDK), `ScriptPluginApi` (what the script bundle gives to the engine) and the exported entry
  point `pandaLoadScriptBundle`. In these names "plugin" means the script bundle; editor plugins
  are a different thing (`context/plugins.md`).
- A layout change bumps `SCRIPT_ABI_VERSION` (40 now); the engine rejects a bundle built for
  another version, so scripts have to be rebuilt. Backward compatibility of the ABI is not needed
  (the engine is not released). The ABI is flat and C-compatible: the way to Swift, C# or Java is
  not closed, but nothing is complicated for them in advance. `getManifest` (v28) answers
  `ScriptBundleInfo`, flat arrays owned by the bundle; the engine copies them into its own
  `ScriptBundleManifest` (strings and vectors) right after the bind. `font_ReadData` (v30) hands
  the SDK the bytes of a font asset (the `FontHandle` fields) in the "return the size / fill the
  buffer" pattern of `ui_LoadStaticResource`. v31 and v32 changed the layout of
  `PandaUI::DrawCommand`, which crosses the ABI with the draw list (the rounded clip mask of a
  command, with a radius per corner). v33 appended `invokeApplicationFocusAtScript` and
  `invokeApplicationPauseAtScript` to `ScriptPluginApi` (`Script::onApplicationFocus` /
  `onApplicationPause`): the editor fires the focus with the input of the Game
  (`PlaySession::updateInput`), the runtime with the focus of the window; the pause comes from
  the window being minimized (`Fern` `WindowMinimized` / `WindowRestored`). An iOS application
  says both of itself (`SceneDelegate.mm`): active — it has the focus; in the background — it is
  minimized, and since no frame comes there, the event is given to the application at once
  (`Fern::dispatchEvents`), before the system holds the process. v38 appended `world_Instantiate`
  to `ScriptHostApi`
  (`WorldAPI::instantiate`): a copy of what a handle names — a duplicate of an entity of the
  world, or a new instance of the world whose asset id the handle is (`instantiate(WorldHandle,
  …)` of the SDK). v39 appended
  `haptics_Play` (`Bamboo::Haptics::play`, through `Fern::playHaptic`). v40: a world has no
  lighting settings any more — the four calls of `WorldLightingAPI` are calls of the sky of an
  entity in their places (`skyComponent_SetAmbientColor`, `…AmbientIntensity`,
  `…EnvironmentIntensity`, `…EnvironmentMap`: `Bamboo::SkyComponentAPI`), and `entity_SetMain`
  is appended (the main one of a kind: `SkyComponentAPI::setMain`, `CameraComponentAPI::setMain`,
  `DirectionalLightComponentAPI::setMain`). v41: the sky is a material (`context/lighting.md`,
  "The sky") — `…EnvironmentIntensity` and `…EnvironmentMap` leave the table, and
  `material_GetFloatValue` is appended (`MaterialAPI::getFloat`: the value a material draws
  with, its own or its parent's).
- Binding is direct: `InnerScriptHook` (the engine-side implementation,
  `Panda/src/Panda/ScriptEngine/InnerScriptHook.cpp`) and `OuterScriptHook` (the SDK-side host
  binding, `PandaSDK/src/Panda/OuterScriptHook.cpp`), with no hidden architecture. **A mistake of a
  script never takes the engine down**: a call about an entity that is gone, a component the
  entity does not have, a material, a mesh or a texture that does not exist, a field a material
  does not have does nothing and answers zeros, and the log says it — once in a run of the game,
  for such a call often comes every frame (`logScriptMistake`). An entity is resolved by
  `resolveScriptEntity`, alone or with the component the call is about. The helpers are public
  (`InnerScriptHook.hpp`) and are used by the contribution tables as well.
- Named contribution tables: `ScriptHostApi::hostApiTable_Find(name, version)` looks in
  `Extensions::scriptHostApis` (`ScriptHostApiTable {name, version, table}`; the version must match
  exactly, `nullptr` means there is no such contribution). A module extends scripting without
  touching the layout of `ScriptHostApi`. Terrain: the ABI is
  `Modules/Terrain/engine/include/Panda/Terrain/TerrainScriptApi.hpp` (`"terrain"` v1, `TerrainHostApi`),
  the engine side is `TerrainScriptHost.cpp`, and on the SDK side `Bamboo::TerrainAPI` resolves the
  table lazily (every call returns `false` when there is no terrain).
- Decision (October 2026): the flat ABI stays; scripts do not become direct C++ dependencies on
  the engine. It is what makes the shadow-copy reload reliable, keeps the SDK small and tolerant
  to compiler differences, keeps exported games free of engine sources and keeps the way to other
  languages open. What scripts share with modules is the model: the script host becomes a
  `WorldSystem` in the frame phases, component fields go through Rain metadata with one generic
  call, and modules extend the script API through `scriptHostApis` (`context/plugins.md`, the
  plan).

### Lifecycle and order

- `Bamboo::Script` has `start` / `fixedUpdate` / `update` / `lateUpdate`. `fixedUpdate` runs
  before every physics step with the step length (the place for forces and motor targets; the
  transforms hold the exact body poses); `update` and `lateUpdate` run once a frame.
  `Input::isKeyJustPressed` answers per frame, and inside a step (`Input::beginFixedTick` /
  `endFixedTick`, set by `World::update`) per step: one press — one step, the first after it.
  Events are processed after `Input::nextFrame`, so a press belongs to the current frame. Before
  the first frame (the runtime calls `start` from `onAttach`) nothing counts as pressed.
  `lateUpdate` gives a deterministic order "gameplay → camera / parallax / follow" (it cured
  camera jitter in a platformer example). A `postLateUpdate` stage is not needed.
- The order of scripts is the `order` argument of the registration macro
  (`REGISTER_SCRIPT(Class, order)`, carried in `ScriptClassManifest::order`), not a virtual
  `executionOrder()`. `ScriptSystem` collects the scripts of live entities and stable-sorts them
  by `order` on every `start`, `fixedUpdate`, `update` and `lateUpdate` pass; within one order
  value the registry order of entities is kept. The sorted list is not cached.

### SDK API

- `EntityAPI` and `WorldAPI` (loading a world by `WorldHandle`, `findAllByTag`), `Input`
  (keyboard, mouse, touch and multi-touch), `ScriptFieldType::WORLD` for references to worlds.
- **A script places a world in the running one.** A field of the type `WorldHandle` names a
  world — to go to (`WorldAPI::load`) or to place (`WorldAPI::instantiate(world, …)`: a new
  instance, its entities with the ids of an instance); `instantiate(entity, …)` duplicates an
  entity of the world. The host call takes either id: an entity of the running world first, a
  world asset then (an entity never gets the id of an asset: `World::newEntityId`). The cook
  finds the world like any reference: the id passes through `ReferenceCollector`.
- 3D physics from scripts (`Rigidbody3DComponentAPI`, `Physics3DAPI`, `WheelJoint3DComponentAPI`,
  `CharacterMoverAPI`): `context/physics.md`.
- Published script fields get their values from the world only: `ScriptSystem::instantiate`
  writes every field at Play start, and `syncWithManifest` adds a field the world does not list
  with a zero value. The initializer in the script class is not a default. An inspector edit
  during Play reaches the running instance at once: the edit is `EditScriptFieldCommand`, whose
  execute, undo and redo write the value into the world and through `ExternalScript::applyField`
  into the instance. Nothing is read back: a value the script changes itself is not shown.
- The class decides which values a world holds, but only a build that is up to date speaks for
  the class. A pull brings a field and its value in a world together, and the world may be edited
  and saved before the scripts are built: while the loaded scripts are behind
  (`ScriptEngine::isOutdated` — the editor answers it: the sources or the SDK changed since the
  build, or another library lies on disk) `syncWithManifest` keeps a value the build has no field
  for, or has of another type (`ScriptField::inBuild` is false). It is written back as it is, the
  inspector names it under the fields, and neither the form nor the game gets it. With a build
  that is up to date such a value is dropped, and a field of another type starts from zero. A
  running world does not ask: it is not saved.
- A field is one value or a list of values of one type (`ScriptFieldType`: an int, a float, the
  id of an entity or of an asset — 4 bytes each). An asset of a kind the core does not know by
  name — a kind a module brings, an audio clip — is the one type `ASSET` plus the name of the
  kind: the module declares the handle in its SDK part (`BAMBOO_ASSET_HANDLE(AudioClipHandle,
  "audio")`, `Bamboo/Base.hpp`), `ScriptFieldInfo::kind` carries the name over the ABI, the
  manifest keeps it (`kind`), and the inspector shows the asset well of that kind
  (`makeScriptValueEditor`). A world file holds the type and the id, not the kind: a value whose
  field now names another kind is reset (`ScriptSystem::syncWithManifest`). In the class a list is a `std::vector` of the
  type (`ScriptRegistry::FieldShape`); the manifest says `list`; the engine holds the value as
  `ScriptFieldValue` — a variant of the three scalars and the three vectors, whose shape *is*
  the list flag; a world file writes a list as an array in `value` (`ScriptFieldDto`); the ABI
  sets a field with an array of items and their count (`SetFieldValueFn`, one item for a plain
  field). An edit of the items of a list — added, removed, moved — is a history step of its
  own (`EditScriptFieldCommand`, `discrete`), an edit of one item merges like any value.
- **A script gets an asset from a field, never from a number.** The handles of what the engine
  holds (`TextureHandle`, `MaterialHandle`, `WorldHandle`, `FontHandle`, `MeshHandle` —
  `BAMBOO_RESOURCE_HANDLE` — and the handles of module kinds, `BAMBOO_ASSET_HANDLE`) have no
  public constructor from an id: the SDK makes them
  (`Bamboo::Internal::HandleAccess`) from a field the engine set or from the answer of a call,
  and `id()` only reads. This is what makes the cook of a game complete without a list kept by
  hand: every asset a game can touch is named by a file the cook reads
  (`context/export.md`). An `EntityHandle` stays a number — entities are not cooked. C++ does
  not stop a script from forging a handle through memory; that is outside the contract, and
  such a handle works only for an asset that is in the game anyway.
- PandaUI is used in the SDK directly (it is not duplicated in Bamboo). Only events, draw data
  and handles cross the ABI, not the object model.
- `Bamboo::Net` (`PandaSDK/include/Bamboo/Net.hpp`): HTTP, TCP and UDP for scripts, a thin layer
  over `Fern::Net` inside the bundle that uses the Fern types as they are; nothing of it crosses
  the ABI — the runtime rides on the three hooks of Bamboo::Async (`context/networking.md`,
  section 7).
- Fonts of the project in the UI of a script: a font file is an asset (`FontAsset`, the file-based
  kind `font`, `AssetType::FONT` = 11: the editor and the runtime read the `.ttf` as it is, the
  export copies it into `Fonts/`); a script publishes a `FontHandle` field
  (`ScriptFieldType::FONT`, picked in the inspector like a texture) and turns it into a
  `PandaUI::Font` with `Bamboo::UI::font` / `registerFont`. The SDK's `WindowRegistry` reads the
  bytes through `font_ReadData`, rasterizes the face once per family (`fontFamily("asset:<id>")`)
  with the built-in font as the fallback and sets the atlas into every window, present and future;
  the asset is the data only, which sizes and windows get an atlas is the host's business. The
  editor previews the face the same way from the asset bytes (`EditorHost::assetFont` →
  `EditorUI::fontFamilyForAsset`, cached by the hash of the bytes so a Reload shows the new face).
- Rain is the serialization library. `Rain::UUID` must be written fully qualified (it conflicts
  with the platform `UUID` on MSVC). The binary coder is for cooked runtime data. Data worked on
  without its type — the file form the instances of worlds diff and patch, a section of a module that is not
  loaded, the messages of the MCP server, the keymap — is a JSON value of Rain (`Rain::Value`,
  `parseJson`/`writeJson`; `JsonEncoder::encodeValue`, `JsonDecoder::decodeValue` and the value
  entries of `WorldMapper` go between typed data and values without text). RapidJSON is private
  to Rain: nothing else includes it.

## Multithreading (PandaAsync)

`PandaAsync` (`PandaAsync/`; the API is in `PandaAsync/include/PandaAsync/`) is a separate
library: a worker pool, priority queues, completion on the main thread and cooperative
cancellation. It depends only on the C++ standard library. `Scheduler::post` queues a completion
without a worker job from any thread (the network stacks of Fern report through it); it is dropped
like any completion when it or its group is canceled. The engine `Scheduler` lives in
`Application` (`Application::getScheduler()`); `Application::tick` pumps `processCompletions`
once per frame. Consumers: editor fonts and icons, the project build, the baking of occlusion
volume chunks, the terrain build wave and the flora grain texture.

### Model and invariants

- A job has two phases. `work` runs on a worker: pure computation, IO or decoding over plain data.
  `complete` runs on the main thread and applies the result to World, assets, the renderer, the
  GPU or PandaUI.
- `work` receives only immutable snapshots, plain data and version ids. It must not capture
  `World`, `Entity`, `Asset*`, Miren/GPU handles or PandaUI nodes.
- The typed `submit` requires an explicit `<TResult>` (the result may be move-only).
  `processCompletions` runs only on the registered main thread. A canceled or failed job does NOT
  call `complete`.
- Teardown: `cancelAll()` and `waitAll()` before the scheduler is destroyed. `waitAll` does NOT
  run completions. A scheduler that is a class member must be destroyed first, that is declared
  last, so that the workers are joined before the data that `work` reads is destroyed.
- A pool is sized for its task, not for the hardware: `SchedulerDesc::workerCount` defaults to 2
  and the scheduler of a script bundle has 2 workers. The engine scheduler in `Application` is
  the exception: it takes `hardware_concurrency() - 2` workers when the machine has more than 4
  hardware threads, otherwise 2.
- PandaAsync is linked statically into both the engine and the script bundle, so a script bundle
  has ITS OWN pool. This keeps unloading safe: no scheduler is shared across the ABI.
- A result may become stale between the start and the completion of a job, so results are
  accepted by version (the terrain pattern). `RuntimeMeshAsset::update` is main-thread only; the
  renderer skips a mesh whose buffer is invalid (a legitimate transient state).

### Bamboo thread-safety contract

The whole Bamboo API is main-thread-only by default. Worker-safe are only value and math types,
plain containers and the cancellation context; `Logger` is NOT worker-safe yet. The ban is enforced
in code: `Bamboo::Internal::requireMainThreadApi("ApiName")` runs before the host call and checks
against the main thread registered when the bundle was loaded (`pandaLoadScriptBundle` runs on the
main thread of Panda). In a debug build a violation fails fast with a diagnostic; in a release
build the guard returns `false` and the caller skips the host call. The guard is applied to the
high-risk APIs (`WorldAPI`, `EntityAPI`, `AssetManagerAPI`, `MeshAPI`, `TextureAPI`,
`MeshComponentAPI`, `DirectionalLightComponentAPI`, `SkyComponentAPI`, `Rigidbody3DComponentAPI`,
`WheelJoint3DComponentAPI`, `Physics3DAPI`); the rest need the same one-liner (see "Open items").

### Script jobs: Bamboo::Async over the scripting ABI

Panda does not own the jobs of a script bundle. The scheduler lives in the bundle (its own
workers, created lazily, 2 of them), and only sync and lifecycle signals cross the ABI:
`async_Update`, `async_CancelAll` and `async_WaitAll`, the last entries of `ScriptPluginApi`.

The engine calls them through `InnerScriptHook` (`updateScriptAsync` /
`cancelAndWaitScriptAsync`):

- `ScriptSystem::update` drains the completions BEFORE the user `update()`, with a budget of 32
  completions or 2 ms per frame (`ASYNC_MAX_COMPLETIONS_PER_FRAME`,
  `ASYNC_MAX_MILLISECONDS_PER_FRAME` in `ScriptSystem.cpp`). This covers both the runtime and Play
  in the editor.
- `ScriptSystem::shutdown` (called by `World::finishRunning`) cancels and waits BEFORE `clear()`:
  workers and deferred completions hold references to script instances.
- `ScriptEngine::terminate` cancels and waits BEFORE `clear()` and before the library is unloaded.
- The three hooks are composed in `OuterScriptHook` (`asyncUpdate`, `asyncCancelAll`,
  `asyncWaitAll`): `Bamboo::Net` goes first in each — its sockets report before the completions
  of the frame, Stop closes them, and its HTTP client is destroyed before the scheduler it posts to.

`async_WaitAll` destroys the scheduler of the bundle (it joins the workers and drops the
completion queue). After it returns no code of the bundle is running anywhere; the scheduler is
created again on the next Play. A long `work` that does not poll `Context::isCanceled()` delays
this moment until it returns: that is the price of cooperative cancellation.

The public API is `<Bamboo/Async.hpp>`: `run(work, complete)` with the result type DEDUCED (no
explicit `<T>`, unlike PandaAsync; a move-only result is fine; a `void` work gets a `complete`
without arguments), an optional `JobDesc{name, priority, group}`, `JobHandle` (`cancel` /
`isCanceled`), `Group` (RAII: it cancels its jobs in the destructor, which makes it convenient as
a script field), `cancelAll` and `isWorkerThread`. `processCompletions`, `waitAll` and the
creation of a scheduler are deliberately not given to the user: the engine drives them.

Smoke test: `PandaSDK/test/AsyncSmokeTest.cpp`, target `BambooAsyncSmoke`. It checks result type
deduction, the work and main phases, move-only results, cooperative cancellation, groups and the
dropping of the queue on `waitAll`.

## Editor: builds of the project

`Project/Build/ProjectBuilds` is everything the editor builds for the open project: its two cmake
projects — the scripts (`Scripts/<Name>`) and the game (`Export/`) — and the runtime data the
second one is built from. `<Name>` is the name of the project, `name` of its `project.json`
(`ProjectSettings::name`, `ProjectLoader::projectName`), never the folder of the project; no path is
stored, the folder of the scripts, the library, the game and its save folder follow from the
name (the template names the CMake projects and targets the same). A folder whose
`project.json` names no project is not opened (`ProjectLoader::readName`, the one gate of the
loader, the File menu, the start screen and the `open_project` tool). A build tree cmake made for another folder (the project was copied or moved) or, for
the scripts, against another PandaSDK (another editor) is removed and made again before the
build: its cache would build the headers of one SDK against the libraries of another. The two have two faces, because they are two different tasks. The
scripts are the inner loop — edit a script, press Play: the library is built, loaded and played — and live
in a tab of the bottom dock, `UI/Panels/CMakePanel`. The export of the game is a task of its own,
done now and then, with choices before it and a result after it: it has a window of its own,
`UI/ExportWindow` (below).

- The actions (`BuildAction`): **Configure** — cmake makes the build tree (again); **Build** —
  compiles, configuring a tree that is not configured yet — and the Export project before every
  build: an IDE project lists its sources when it is generated, and one that cmake generates
  again in the middle of its own build is not read again by that build, so a script file added
  since would fail the link once; **Clean** — deletes the build folder;
  **Cook** — the data of the game alone, without cmake (the Export project only). What is built
  is chosen once (`scriptsConfig`; `exportTarget` and `exportConfig`) and is the builds' own
  state: the panel and the window show and change it, `start(kind, action)` and the commands
  build what is chosen.
- One build at a time: its steps (a cmake command, the removal of a folder, the mark of the
  toolchain) run on a background-priority PandaAsync worker, their lines are collected once a
  frame (`update`), cancellation is cooperative. What the worker shares with the main thread
  lives in a `shared_ptr`, so closing the editor during a build is safe.
- Wiring of the scripts: the panel holds the builds and calls them; it is their
  `ScriptsBuildOutput` (`buildStarted`, `buildOutput`, `buildFinished`), given the output of a
  build of the scripts as it comes. The commands `build.scripts` (Cmd+B), `build.configure`,
  `build.clean`, `build.stop` call the same object. While there is no output the panel says what
  its actions do. Its list of lines is `UI/Widgets/BuildLogView`, shared with the Export window.
- **The toolchain** is a section of the editor settings (`EditorToolchainSettings`, "toolchain" in
  `settings.json`: the machine's, not the project's): the cmake (empty — the one that comes with
  the editor, then the SDK's, then PATH), the generator of the scripts (`-G`; empty — cmake's
  default), the C and C++ compilers (empty — cmake finds them). A field is a command or a path;
  the builds resolve it to a file (`SystemTools::findExecutable`: PATH and the usual install
  folders — a GUI application does not inherit the PATH of the shell) and pass it explicitly
  (`-DCMAKE_MAKE_PROGRAM` for Ninja, `-DCMAKE_C_COMPILER`, `-DCMAKE_CXX_COMPILER`). A build tree
  keeps the generator and the compilers it was made with (`panda-toolchain.txt` in the tree; no
  file — the defaults); a tree made with others is deleted and configured again before the
  build — cmake does not go on with it. The Toolchain button of the panel opens the section. The
  Export project is an IDE project and takes only the cmake.
- **Another version of the editor.** An editor is updated in place: the SDK of the new version
  lies where the one of the old did, and its files may be older than what was compiled with the
  old one. A build goes by the times of the files, so it would find nothing to do, and the
  objects of two engines would be linked together. So a build tree keeps the version of the
  editor that made it as well (`engine=<version>.<build>;` of `panda-toolchain.txt`; a local
  build of the editor has no number: what it changes in its SDK is newer). Scripts built by
  another version are behind — Play builds them — and their tree is made again; an Export
  project made by another version stays, with what was chosen in Xcode
  (`panda_keep_xcode_choice`), and is cleaned before its build.
- Scripts are built by convention, WITHOUT presets: `cmake -S Scripts/<Name>
  -B Scripts/<Name>/cmake-build-<cfg> -DCMAKE_BUILD_TYPE=<Debug|RelWithDebInfo>
  -DPandaSDK_DIR=<the editor's SDK> -DCMAKE_EXPORT_COMPILE_COMMANDS=ON` plus the toolchain, then
  `cmake --build`. A successful Build tells the application (`scriptsBuilt`), and it loads the
  new library: at once, or when the game stops if it plays.
- Export is also built without presets (presets carried machine paths and broke projects on
  another computer): the generator and platform flags of each target are in
  `ProjectBuilds.cpp` (macOS, iOS Simulator, iOS Device → Xcode; Windows → Visual Studio x64;
  Linux → Unix Makefiles), the SDK is passed with `-DPandaSDK_DIR`. `exportTargets()` are the
  targets of the machine the editor runs on — Xcode on a Mac, Visual Studio on Windows,
  makefiles on Linux — and nothing else is offered; the list is never empty: the editor exports
  a game at least for the system it runs on. The build directory is
  `Export/build/<platform>-<debug|release>` (`macos-release`, `ios-device-debug`, `linux-debug`;
  the shell scripts of a project use the same names and the same generators, so a tree made by
  either is built by the other), and the configuration is given at the build
  (`--config Debug|Release`: Xcode and Visual Studio are multi-configuration) — to makefiles when
  the tree is made (`CMAKE_BUILD_TYPE`), which is why each configuration has its tree. The
  configuration is of the code of the game — its scripts and the engine parts of its modules;
  the libraries of the SDK are the ones the SDK ships.
- An export is three steps (`ExportStep`): **Cook** (`cook`: the start world of the project and
  everything it reaches, in one pack, with the manifest and the list of modules →
  `.Panda/Cooked/Runtime`; what is cooked, what is left out and the pack are
  `context/export.md`), **Configure**, **Build**. The cook reads the files on the main thread
  and stops the editor for its time, so `start` only begins the run and the cook waits two
  frames (`update`) — the screen shows that an export runs before it stands still. `exportStep()`
  is the step the run is at, or the one it ended in. `builtGame()` names what a build of the
  chosen target and configuration left: the product (the `.app`, the `.exe`, the executable of
  a Linux game) and, when it runs on this machine, its executable; `runBuiltGame` starts it.
  `openExportProject` is Cook and Configure followed by opening what cmake generated in its IDE
  — for a target that has one (`exportIdeName`): makefiles have none.
- **The Export window** (`UI/ExportWindow`; File → Export Game, the button of the toolbar, the
  command `export.open`) is the whole scenario in the order of doing: what is exported (the start
  world: a setting of the project, chosen here as on its page of the settings — an edit of
  `project.json`, in the game when it is saved), for what (the target, Debug / Release), the
  Export project (shown in its folder: the name, the icon and the signing of the game are its
  files), what stands in the way (unsaved documents with Save All, no start world), the
  action (Build; Open in Xcode / Visual Studio, absent where the project is makefiles; Cook
  Only), how it goes (the three steps, the
  output), what came of it (the game with Show in Folder and Run, what the pack holds by kind,
  the assets the cook left out — a row shows its asset in the Content Browser). The window keeps
  nothing of its own: every frame it shows what the builds and the files say — the run
  (`kind`, `action`, `lastResult`, `lastOutput`, `exportStep`), the built game on disk,
  `report.json` of the last cook (read again when `cookCount` changes). So it can be closed while
  an export runs and opened again, also in another session. What it is set to is a file too:
  the target and the configuration are fields of the session of the project
  (`ProjectSession::exportTarget`, `exportConfiguration`; `ProjectBuilds::exportTarget()` reads
  them) — of the session and not of `project.json`, because the target is the machine's: a
  project exported on a Mac for macOS is exported on Windows for Windows. The export is not a
  page of the Settings window, though both are the second window: Settings are forms over the
  files of settings, and the export is an action with a run and a result; what configures a game
  for good already has its files — the start world in `project.json`, the name, the icon and
  the signing in the Export project.
- What is wrong before the first step — no cmake, no SDK, no project, a compiler of the toolchain
  that is not there, no start world to cook — is a line of the panel and a failed build; the log of the
  editor (the Output panel) says it too. A step that fails leaves one line in the log pointing at
  the panel.

Invariants:

1. One build flow, one build tree. The panel builds into the same directories with the same cache
   variables as the external shell scripts, so the result and the cache are shared. The build logic
   is never forked; it is always plain cmake. A toolchain other than the defaults has to be the
   same on both sides: cmake reads `CMAKE_GENERATOR`, `CC` and `CXX` from the environment of the
   shell scripts.
2. Asynchrony goes through PandaAsync (work → complete plus a per-frame update), not private threads.
3. A successful script build loads the script library (in edit mode at once; a build that ends
   while the game plays is loaded when the game stops).
4. The scope is the open project, not the engine itself.

Known limits: cancellation takes effect at the next line of cmake output; custom cache variables
of a script project are not supported; `ProjectCreator` generates no presets (the template shell
scripts take the SDK from the `PANDA_SDK_DIR` environment variable).

## Editor: reload from disk and agent-facing project files

All project state is readable Rain JSON (`.world`, `.mat`, `.pmeta` sidecars, `.Panda/project.json`)
plus C++ scripts, so an AI coding agent works with the project files directly, and looks at the
result through the MCP server of the editor (the next section).

- A reload synchronizes the editor with the disk (`DocumentActions::syncWithDisk`): first the asset
  registry follows the `Assets` folder (`AssetHandlerEditor::rescanProject`: a new file becomes an
  asset with an id in its sidecar, ids of known assets do not change), then, by modification
  time, one walk over the file documents (see "The document model"): editor settings →
  project settings → assets → the script build → the world. A file changed on disk is reread; a
  file changed on disk AND in memory asks which version stays. After `project.json`: the shader
  features are applied, a module switched on in the file opens the project again (module
  contributions come before the asset registry and the world), a module switched off needs a
  restart. A loaded shader is also compared by the text its sources expand to
  (`ShaderCook::isStale`), so a changed fragment stage or include reloads it. A broken world or
  settings file is logged and the memory is left untouched. There are two ways into it, and
  neither is a command of the user: the disk watch (`takeDiskChanges`), and the `reload` tool
  of the MCP server (`reloadFromDisk`: it also stops the game, always follows the tree, and
  treats a file changed on disk AND in memory as a question — which the tool answers with a
  failure that names the conflict).
- **The disk watch** (`App/DiskWatch`): the editor follows the files it works on and takes
  what changes there by itself — the user never asks the editor to read the disk (there is no
  Reload command and no Refresh button). A `Fern::FileWatcher` watches, of the editor, its
  `settings.json` and its `keymap.json`, and of the open project what a reload reads: the
  `Assets` folder, `project.json` and the script library (not the caches and the build
  folders). `DiskWatch::update` runs once a frame: it takes the told paths, and when something
  waits it calls `DocumentActions::takeDiskChanges` — the walk above, in which nothing is asked
  and nothing is interrupted (the keymap is no document: `Commands::reloadKeymap`):
  - it takes **only while the editor is the application in front** (one of its windows has the
    keyboard: `Fern::Window::isFocused` of the main and the second window, asked every frame). What changed
    while it was behind is taken when it comes back. An editor nobody is at (`--unattended`) is
    behind until the MCP tool `focus` says otherwise: an agent calls `reload`, a test decides
    when "the user comes back";
  - a change waits a quarter of a second of silence (a file is written in pieces, a program
    writes several files), two seconds at most; it waits while the game plays (Stop takes it),
    while a button of the mouse is held and while a dialog is open;
  - **a document with unsaved edits is never replaced**: it stays changed on disk, and saving
    it asks which version stays (`resolveConflict`);
  - **a module switched on in `project.json`** opens the project again — that would drop what
    is unsaved, so it happens when nothing is (`FileDocuments::hasUnsaved`): at once, or as
    soon as the user has saved, and the log says what it waits for. A module switched off
    stays until a restart, and the log says so;
  - the registry reads the tree again (`rescanProject`) only for news of the tree —
    `AssetHandlerEditor::classifyDiskChange`, by the rules of the scan: an asset gone, a folder,
    a sidecar or an importable file come. The content of a known file costs its own reread; a
    sidecar the editor wrote itself and a file that came and went (what a program writes next
    to the file it saves) are nothing. Measured on a generated project of 5000 assets (debug
    editor): a changed file is taken in about a millisecond, news of the tree in about 0.4 s
    (the scan reads every sidecar — an update of the registry by the told paths alone is the
    next step if projects grow that large).
- **The import of a model follows the content of its file.** What the import makes of a glTF
  is files of the project — the settings in its sidecar, the `.mat` of its materials, the
  sidecars of its pictures — so it is made again when the file says something new, whoever was
  looking. The sidecar keeps the mark of the content the import was made from
  (`MeshSettings::sourceHash`; `AssetImporterBase::gltfContentHash` — a hash of the bytes
  without the carriage returns, so a checkout with other line endings is the same content),
  and `AssetImportPipeline::importModelIfChanged` compares and imports. The registry asks
  wherever it meets the file: for the models that are not loaded at the end of every scan and
  in every synchronization that does not scan (`AssetHandlerEditor::importChangedModels` — by
  the time of the file first, kept in memory since the last comparison, then by the content),
  and in `reload(id)` for a loaded one — a loaded model is a document, the walk takes the change
  of its file by its rules about unsaved edits. So a model its tool wrote while the editor was
  closed, or while nothing used it, arrives like one written under the eyes of the editor; a
  file that only got another date is not imported, and a value set by hand in a material lasts
  until the file says something else. An import writes only what it changes: a `.mat` that is
  the same already — as the editor loads it, with the fields of its shader — stays as it is, and
  a material on a shader of the project keeps the fields it has (the import adds none). The
  Reimport command of the Content Browser
  (`AssetHandlerEditor::reimport`) imports whatever the mark says. Measured on a generated
  project of 5000 assets, 1000 of them models (release editor): the comparison by content at
  the opening — 0.14 ms a model; by time — 2.4 µs a model in a scan, 11 µs in a
  synchronization without one (the scan has just read the folders).
- What an agent gets: `PandaSDK/docs/` is copied into the SDK; `.Panda/scripts-manifest.json`
  is written on every script bundle load (classes, script fields, field ids, types, `list`); the project
  template `Templates/GameProject` carries `AGENTS.md` (the rules and the file formats for any
  coding agent; `CLAUDE.md` only imports it) and `.claude/skills/*` for Claude Code. The
  user-facing version is `PandaSDK/docs/guide/agents.md` and `PandaSDK/docs/reference/text-editor.md`.

## Editor: the MCP server

Files are the way an agent changes a project; they cannot show it the result. The editor
therefore answers an agent through an MCP server (Model Context Protocol), and the server holds
only what a file cannot do: to look, to read what the editor said, to make the editor take the
files, to run the game. There are no tools that edit a world or an asset — that would be a
second way to do what a text file already does. The user-facing page is
`PandaSDK/docs/reference/mcp.md`.

- `Panda::Mcp::Server` (`Panda/Mcp/McpServer.hpp`, the core): the protocol over `Fern::Net`. The
  transport is Streamable HTTP in its smallest form — one endpoint `/mcp`, a POST with one
  JSON-RPC message, one JSON answer, no session and no event stream, so a restart of the
  application is invisible to the client. It owns no thread: `update()` once a frame on the main
  thread accepts, reads, runs the tools and writes without blocking, and a tool touches the
  engine like any other code of the frame. A tool that needs several frames returns a
  `PendingResult` the server asks every frame. The server binds the loopback address and refuses
  a request whose `Host` or `Origin` is not local (DNS rebinding). Every message — the request,
  the arguments a tool gets, the answer — is a `Rain::Value`; the input schema of a tool is JSON
  Schema text, read once when the tool is added. The class knows nothing of the editor: a game
  runtime can host one the same way.
- `EditorMcp` (`PandaEditor/src/Mcp`; a group of tools is a file of `Tools`, what a gesture over
  the window is made of is in `Window`): the tools of the editor — `status`, `logs`,
  `screenshot`, `reload`, `focus`, `save`, `play`, `stop`, `build`, `export`, `camera`, `open_world`,
  `open_project`, `create_project`, `show`, `command`, `ui`, `pointer`, `key`, `game_input`,
  `restart`, `quit`.
  What the editor does with worlds placed in worlds is commands (`world.saveSelection`,
  `world.place`, `instance.unpack`, `instance.openWorld`, `instance.revert`, `instance.apply`,
  `instance.applyForced`) — an instance itself is written as text. `build` starts a build
  of the project (`ProjectBuilds::start`) and answers when it has ended with what cmake said
  (`ProjectBuilds::lastOutput`): the compiler errors of an agent's own code come back in the
  answer, where the CMake panel alone would have them. `export` is the game as it will ship:
  it cooks the data and answers with the account of the cook — what the pack holds by kind, its
  largest files, what was left out — lists the files of the pack, and plays the built game by
  itself for a number of frames, answering with its log, how it ended and the picture of its
  last frame (`context/export.md`, "A check run"). `open_project` switches the editor to
  another project the way File → Open Project does (the answer first, the switch a few frames
  later, like `restart`). `create_project` makes a new project the way New Project of the start
  screen does (`ProjectLoader::createProject`) and switches to it the same way: `path`, `name`
  and `language` — one of the languages the SDK of the editor is packaged for, which `status`
  lists (`editor.languages`) next to the language of the open project (`project.language`;
  `context/bindings.md`). `show` brings a panel, the settings, the tab of an asset
  or the inspector of an entity in front — a click, not an edit: with the `window` screenshot
  (`settings` or `export` for the second window) it is how an agent looks at the editor's own UI.
  `command` lists the commands of the registry, runs one by id and rebinds its keys: what the
  editor can be asked to do is asked by name, and a new ability of the editor an agent needs
  becomes a command or a tool — pressed keys and clicks are for testing the UI itself.
  `play` starts the game in the world on screen, or with `from: "startWorld"` in the start
  world of the project (it does not change what the Play button remembers); while the game
  plays, `status` names the world it is in (`playing`: not always the active one — the start
  world, a world a script went to). A
  tool acts as the user does, through the same functions of the application (`EditorLayer::play`,
  `restartEditor`; `DocumentActions::reloadFromDisk`, `saveAll`), at the start of a frame, before
  the frame is built.
- `pointer` and `key` are the hands for that look: when the editor itself is the work, an agent
  presses what it sees. A gesture is a list of steps played one a frame into the UI context of
  the chrome (`PandaUI::Context::handlePointerDown` and the rest — where
  `PandaUI::FernMiren::Platform` puts the events of the window), so a hover is a frame older than
  the press that follows it, as with a hand. While a gesture plays, the real mouse is not heard
  (`EditorUI::setPointerOverridden`).
  The World view follows too: its surface is a view that collects the pointer for the gizmo, the
  tools and the camera (`ViewportView`). This is still not a way to edit a project: the files
  are.
- `game_input` is the hands for the game that plays: keys, the mouse with its wheel and fingers go
  the way the events of the window go to a game (`EditorLayer::postGameEvent`: the game UI first,
  then `Panda::Input`), one gesture a call. From the first gesture until Stop the game is *driven*
  (`PlaySession::setDriven`; in an editor started with `--unattended`, from the start of Play): it
  has the input whatever has the focus, and a cursor it locks is a
  cursor of its own (`Input::setCursorVirtual`) — `ApplicationAPI::setCursorLocked` is remembered
  and answered back, the real cursor stays with the user of the machine. The moves of the mouse
  of a gesture are the deltas such a game looks around with.
- `ui` is the same window as elements instead of pixels (`context/pandaui.md`, "Elements: what a
  UI test sees"): what every control is, the id it was given, the label it shows, the value it
  holds, its frame in the coordinates of a `window` screenshot. A `path` names elements, and
  `pointer` and `key` take the same path as `target` in place of a point. The place of a
  gesture is then found anew every frame until it is good (`McpTools::Target`): the
  path names exactly one element, the element is enabled, a row a tree has not made yet is
  asked for, the scroll views around it bring it into sight, it stands in the same place two
  frames in a row (a section that opens moves what is in it), and the press reaches it
  (`Context::viewAt`) — else the call fails after its `wait` and says why: nothing by that name
  and what is there instead, several by that name, disabled, covered by a dialog. A click never
  lands on something else. `ui` waits the same way for what it is asked about (`gone`, `count`,
  `value`, `label`), so a script that drives the editor has no pauses in it. The parts of the
  editor carry ids for this: a dock its place (`leftDock`, `rightDock`, `bottomDock`,
  `centerDock`: `centerDock/tab:world.world` is the tab of a world), a panel its id
  (`contentBrowser`, `output`), the parts of a world tab theirs (`worldEditor`, `hierarchy`,
  `viewport`, `game`, `inspector`), its sections the names of their components, a field of a
  script the name of the field in the class, the buttons of the toolbar what they do (`play`,
  `playFrom` — its menu —, `undo`, the switch `view`), the bar of the viewport its tools (`move`,
  `rotate`, `scale`, `cameraWay`), the buttons of the strip `show.<id>`, the two of a world tab
  `showHierarchy` and `showInspector`.
- A UI test of the editor is a client of these three tools and nothing more — the editor has no
  test code in it. A test starts the editor on a copy of a project (`--unattended`, `--user-data`
  and `--mcp` below), uses it by paths, and checks what the editor shows (the elements) and what
  it writes (the files of the copy: the contract of a project is its files). The tests and what
  runs them live with the project they run on, in the repository of the tests
  (`PandaTests/EditorUITest`, checked out next to this one; its `Tests/README.md` is how a test is
  written).
- `focus` tells the editor that it is the application in front, or behind — what the disk
  watch follows ("Editor: reload from disk", above). The window of an unattended editor does
  not decide it (nobody is at the screen), so a test says when the user comes back; `status`
  answers with `disk.inFront` and `disk.waiting` (a change on disk is seen and not taken yet).
- `reload` with `discard` is "the disk wins": `DocumentActions::revertUnsaved` rereads every
  document that has unsaved edits, then the reload proper takes what changed on disk. Without it
  a reload only reads the files that changed, and a file that changed under unsaved edits is a
  conflict the tool reports.
- Nobody is at the screen while a tool runs. `SystemTools::Unattended` is a scope in which a
  native blocking dialog is not shown: the save-changes question answers as the scope says, a
  file dialog answers "cancelled", and the scope records the question — the tool fails with it.
  The guard sits at the bottom, in the dialog functions, so a dialog added later is covered.
- The server belongs to the project: the `"mcp"` section of `project.json`
  (`ProjectMcpSettings`: `enabled`, `port`) switches it, because the port is what the client
  configuration of the project (`.mcp.json`) names. `EditorMcp::update` compares the section
  with what runs every frame; a taken port is reported once. The template project has the
  section on and a `.mcp.json`. For work on the editor itself the command line overrides it:
  `--mcp <port>` (`EditorLaunch::mcpPort`) makes the server listen from the start whatever is
  open — the start screen included, where only `status`, `logs`, the `window` screenshot,
  `pointer`, `key` and `quit` have something to act on; a restart carries the flag over.
- `screenshot` reads the output texture of a viewport (`ViewportSurface`): the tab of the
  viewport comes forward and takes the focus (one viewport renders per frame), a few frames
  pass, `Miren::readTexture` reads the texture back, and the picture is scaled down by area
  averaging and packed as PNG (miniz); the viewport that rendered before gets the focus back.
  The buffer is owned by the render command too, so a dropped connection frees nothing early.
  The `window` view is the editor itself: the chrome as it was last drawn is submitted once
  more (`EditorUI::renderTo`) as a pass into a texture of the size of the window — the window
  is drawn as always, the system menu bar and title are not part of the picture. An agent that
  changes the editor sees its panels this way.
- `logs` answers from `Foundation::LogHistory`: the last lines of both logs (`LOG_*` of the
  console and `LOG_*_EDITOR` of the Output panel) kept in memory with sequence numbers. The
  editor enables it at the first line of `main`; a game leaves it off.
- `restart` and `quit` answer first and exit a few frames after the answer has left
  (`Server::hasUnsentData`). The new instance gets `--project <path>` (`EditorLaunch`), the
  command line a restart of any kind uses: the session file is shared by every running editor.
- An editor that is itself the thing under test runs on user data of its own: `--user-data
  <dir>` (`SystemTools::setUserDataDirectory`) puts the settings, the session, the keymap and
  the plugins of the instance into that folder instead of the folder of the system, so the
  layout and the settings of the user stay as they are and a comparison of pictures does not
  depend on what the user did in between; a restart carries the flag over.
- `--unattended` (`EditorLaunch::unattended`) is an editor nobody sits at, for its whole run: a
  UI test, a script. The mouse and the keyboard of the machine are not its input and it starts
  without taking the keyboard from the application the user works in — both are
  `Fern::setUnattended`, the one switch of the platform for an application nobody is at (the
  input events of the machine and file drops never reach the event queue; what a test sends
  goes into the UI context directly), so a hand on the machine cannot reach a test — but for
  what the system itself does with a window: its close button and Quit close an unattended
  editor as they close any, and a tool that waited for an answer finds the connection ended.
  The log of an editor says who asked it to close (`The editor closes: its window was closed`;
  Quit; the command File, Exit; the tool `quit`). The window has one size whatever the display
  and the last session; a native dialog is never
  shown (an `Unattended` scope for the life of the layer); it does not look for updates; the UI
  shows every change at once (`PandaUI::setAnimationsEnabled`), so what reads the window reads
  it as it ends up. A restart carries the flag over.
- `--animation-speed <factor>` (`EditorLaunch::animationSpeed`) runs the animations of the UI
  that many times as fast — 0.05 shows a transition twenty times slower, so that a `screenshot`
  catches it on its way — and lets them run in an unattended editor; the setting of the user
  (Settings → Editor → Appearance → Animations) turns them off all the same. A restart carries
  it over. A UI test holds at any speed: the elements are of the views as they are, not as they
  are drawn (`context/pandaui.md`, "Animation").

## Open items

- Worlds: an open world that is not active keeps what its systems built for drawing (the
  meshes of a terrain) until its tab closes. Releasing it on deactivation is
  a hook the world systems do not have yet.
- Scripting: the engine-side duplicate of the main-thread guard in `InnerScriptHook` (protection
  against bypassing the SDK) is not done.
- Scripting: `requireMainThreadApi` covers only the high-risk Bamboo APIs; the remaining ones are
  deferred.
- World asset streaming is deferred and should be designed together with culling. The mechanism
  exists (the `Scheduler` in `Application`); the policy does not. It should be one system with
  demand-driven residency (NOT eager-all): culling plus distance define the working set; what
  enters it is loaded (an async job plus a `FallbackTextureAsset` placeholder), what leaves it is
  unloaded, prefetch is wider than the frustum, and there is a budget per frame. Mip streaming is
  optional and comes later. Today textures are loaded lazily and synchronously on first draw; the
  hitch is acceptable.
