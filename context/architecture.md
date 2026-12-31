# Architecture

The libraries, who may depend on whom, what a project is, and the rules that hold everywhere.
The subsystems have documents of their own: see [README.md](README.md).

## Libraries

| Library | What it is |
| --- | --- |
| `Foundation` | Logging and its history, asserts, memory, the profiler, hashes. It lives in `Fern/Foundation`: whoever takes Fern alone takes it along. |
| `PandaAsync` | Background jobs ("Background jobs" below). |
| `Rain` | Serialization: JSON, YAML, binary. `Rain::Value` is JSON without a type. RapidJSON is private to it. |
| `Fern` | The platform: windows, input, files, the network (`platform.md`, `networking.md`). |
| `Miren` | The renderer over Metal, Direct3D 11 and OpenGL/GLES. `MirenTools` bakes the shaders (`rendering.md`). |
| `PandaUI` | The UI library of the games and of the editor (`pandaui.md`). |
| `Panda` | The engine: the application loop, worlds (`world.md`), assets, the script host (`scripting.md`). |
| `Modules/<Name>` | Engine systems a project switches on: Physics, Terrain, Particles, Audio (`plugins.md`). |
| `PandaSDK` | What a project is built with: Bamboo (the script API) with its headers, two prebuilt libraries, the resources of the engine, the template of each language. No sources and no headers of the engine. |
| `PandaRuntime` | The runtime of an exported game: one function its `main` calls. |
| `PandaEditorKit` | What the editor parts of modules are written against: form widgets, `EditorHost`, the registries of `EditorExtensions`. |
| `PandaEditor` | The editor (`editor.md`). |

## Who depends on whom

- The runtime, the SDK and the editor never mix. `Panda` knows neither `PandaRuntime` nor
  `PandaEditor`; the Kit knows `Panda` and `PandaUI`, not the editor; a game knows no editor code.
- `PandaUI` knows nothing of the engine, the platform or the renderer. What joins two independent
  libraries is a target of its own, inside neither: `PandaUI/backends/fern-miren`.
- `Miren` depends on `Fern` for the context interface, never the other way. Fern makes a GL context
  and knows its loader; Miren loads the GL functions through it on the render thread.
- The entry point belongs to the application, not to Fern: a game has its `main` in `Export/`, one for every
  platform.
- Foundation, PandaAsync, Fern, Miren, Rain and PandaUI build alone and have read-only mirrors
  (`infrastructure.md`, "Mirrors"). What only such a library needs lies in its own `Vendor`.
- A tool outside the tree builds the engine as a subproject:
  `add_subdirectory(<checkout> panda EXCLUDE_FROM_ALL)` with `BIN_DIRECTORY` and
  `PANDA_APP_SHADER_ROOTS` set before it. The CMake of the engine therefore says
  `PANDA_ROOT_DIRECTORY`, never `CMAKE_SOURCE_DIR`.

## Builds of the engine

- The graphics backend is fixed at build time by `PANDA_SHADER_BACKEND`: Metal on Apple, D3D11 on
  Windows, OpenGL elsewhere.
- `PANDA_EDITOR_API` compiles the editor's side of the engine libraries (`PND_EDITOR`). It changes
  the layout of engine classes, so everything that links the engine is compiled in one tree. A game is
  not: what it calls of the engine is C (`PandaRuntime.h`, the ABI of the scripts), and the SDK has no other
  header of it.
- **The SDK has two libraries, and nothing is in both**: `PandaSDK`, which scripts are linked with (Bamboo,
  the C API of the languages, PandaUI), and `PandaRuntime`, which a game takes besides (the runtime, the
  engine with every module, the third-party code). A linker takes what is used, and nobody outside has to
  know the parts. `platform.json` next to them says what a build has to know: the graphics API, the oldest
  system.
- One library of all of it would bring the engine into the scripts: a linker takes the first object that has
  what it looks for, also when that is a function of the standard library.
- The oldest macOS or iOS a game runs on is that of the libraries: the tree that packs the SDK names it
  (`CMAKE_OSX_DEPLOYMENT_TARGET`), cmake reads it from `platform.json`. A package of Swift cannot read it, so
  the template of Swift repeats it.
- In the package `include/` is an ordinary folder and `vendor/include/` a system one. Xcode leaves
  system headers out of what an object depends on: scripts compiled against an older header would
  be linked with a newer library.
- The smoke tests hold what no scene shows: `PandaSmoke`, `MirenSmoke`, `RainSmoke`,
  `PandaAsyncSmoke`, `FernFilesSmoke`, `FernNetSmoke`, `PandaUISolverSmoke` with `PandaUISmoke`,
  each with a script (`panda_run_smoke.sh`), and the target `BambooAsyncSmoke`.

## A project

A folder of text files with no absolute path in it.

| Path | What it is |
| --- | --- |
| `.Panda/project.json` | The settings of the project (`ProjectSettings`). A folder whose file has no `name` is not a project. |
| `.Panda/session.json` | What was open, the cameras, the platform of the export. Not in version control. |
| `.Panda/sdk` | A link to the SDK, made by the editor: the one path the files of a project know it by. Not in version control. |
| `Assets/` | The assets: exactly the files of this folder. Nothing else in the project is an asset. |
| `Scripts/<Name>/` | The code of the game (`scripting.md`, `bindings.md`). |
| `Package.swift`, `<Name>.xcodeproj`, `Cargo.toml`, `build.zig`, `.clangd` | What the tools of the language look for at the root. |
| `Export/` | The built game: its `main`, its icon, how it is built (`export.md`, `editor-builds.md`). |

- `<Name>` is the `name` of `project.json`, never the name of the folder. The library, the game and
  its save folder follow from it.
- **A world has no settings.** How it looks is components of its entities (`world.md`, "The main one
  of a kind"); what a frame may cost is sections of `project.json`, read through
  `GameContext::getProjectSettings()` in the editor and in a game alike. A section marked
  `editorOnly` does not reach the game.
- A game starts in `startWorld` and carries the worlds it can reach from there. There is no list of
  scenes.
- The editor's own files are in the user data folder: `settings.json`, `keymap.json`,
  `session.json`, the backups.

## Rules that hold everywhere

- **A process is one project and one game.** The registries, the modules and the script bundle are
  process-wide, and a module cannot be unloaded. Another project opens in another process.
- **A game reads one pack of cooked data**, never the files an author edits (`export.md`).
- **The id of a built-in asset means one thing forever** (`BuiltinAsset::…`): project files hold it.
  A new one takes a new number, a retired one leaves its number unused.
- **The blocks of the engine shaders (`PANDA_*`) grow at the end only.** A block, a field, a feature
  or a system texture is never renamed: they are the contract of every project shader
  (`shader-features.md`). A field of a material template is never renamed either: a `.mat` keeps its
  value under the name.
- A file written for the user is written whole or not at all: `Fern::writeFileAtomically`.
- Data worked on without its type — the messages of the MCP server, the patches of instances, the
  section of a module that is not loaded — is `Rain::Value`. Write `Rain::UUID` in full: MSVC has a
  `UUID` of its own.

## Background jobs

`PandaAsync` is a pool of workers with completions on the main thread
([its README](../PandaAsync/README.md)). The engine's scheduler is `Application::getScheduler()`;
`Application::tick` runs the completions once a frame. Nobody makes a thread of their own.

- **work** runs on a worker and gets plain data and version numbers only: never a `World`, an
  `Entity`, an asset, a Miren handle or a view.
- **complete** runs on the main thread and applies the result; a canceled job never gets there. The
  result may be out of date by then, so it is accepted by version.
- `cancelAll` and `waitAll` come before a scheduler is destroyed. One that is a member is declared
  last, so that it goes before the data its work reads.
- PandaAsync is linked into the script bundle too: the bundle has a pool of its own and unloads
  safely (`scripting.md`, "Jobs of a script").

## Open items

- Streaming of assets is not designed. It should be one system with a budget per frame, where
  culling and distance name what has to be in memory. Today a texture loads at its first draw.
