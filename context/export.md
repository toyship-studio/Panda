# Export: the cook, the pack and the check of a game

How a project becomes a game. The build itself: `editor-builds.md`. Code:
`PandaEditor/src/Project/Export`, `Panda/Runtime`. For users: `PandaSDK/docs/reference/export.md`,
`PandaSDK/docs/reference/export-check.md`.

A game is its program and one folder of data, `.Panda/Cooked/Data`, which a build copies as it is:

- `project.bin`: the start world, the name, the modules, the shader features and the settings a game reads;
- `Assets.pak`: the assets;
- the resources of the engine for the platform, taken from the SDK, without those of the modules the project
  does without.

`report.json` next to that folder says what the cook made and is no part of the game. The data is made anew by
every cook. **The cook knows what a game is made of, a build does not**: a build of cmake, of Xcode and of Swift
copies the same folder.

## The cook

- **It is a function of the files of the project**, not of what the editor holds. An unsaved edit is not in
  the game, and the cook names such documents. It writes under `.Panda` and nowhere else.
- **An asset is in the game when something in the game leads to it**: from the start world, through what
  every used asset names, until nothing new is found (`collectUsage`). There is no list of scenes and no
  list kept by hand.
- **Nothing may reach an asset around the files.** A reference is a field: a handle of the script API
  cannot be made from a number, so nothing works in Play and is missing in the game. A new call that takes
  a path or an id would be a hole.
- References are found by encoding: `ReferenceCollector` is a Rain encoder that keeps the ids that pass
  through it, so components of modules need no code. A file kind of a module that names assets has the
  hook `AssetKind::encodeReferences`.
- **What is left out is shown**: a warning, the list in the report, the Left Out tab of the window. It is
  the price of cutting by reach. It is known as of the last cook only: to find it means to read every
  world, which would freeze the editor after each save.
- Assets are the files of the folder `Assets` and nothing else. Scanning the whole project once took the
  shaders of a built game for assets.

What an asset becomes:

| Asset | In the pack |
|---|---|
| world | binary Rain, registered data only, instances as plain entities |
| material, chain | binary Rain; a material with the whole layout of its shader |
| texture | the file the import cooked, the same bytes the editor loads |
| model | arrays of vertices and indices: glTF is read once, by the cook |
| shader | the cooked pair for every backend, with the features of the project |
| font, sound, terrain, a kind of a module | the file as it is |

So the runtime reads no glTF, PNG, HLSL or JSON.

## The pack

- One file: a header, a table of contents, the files. Nothing is compressed: textures already are for the
  GPU, and starting a game costs the table.
- The version is checked and there is no migration: the data and the game are made together.
- **A loader takes a path and knows nothing of packs.** It opens its file through `GameFiles`; the runtime
  mounts the pack at the folder of the cooked data. A loader that opens the file system by itself works in
  the editor and finds nothing in a game.

## The check run

A built game checks itself with nobody at the screen (`Panda/Runtime/CheckRun.hpp`):

- `PANDA_CHECK_FRAMES=<n>` plays n frames and exits: 0 it ran, 2 its data did not load, 3 it hung.
  `PANDA_CHECK_SHOT=<file>` writes the last frame.
- It disturbs nobody: its window takes neither the keyboard nor the input, and its save folder is its own
  and temporary.
- The `export` tool does it from outside: `cook`, then `build` with the target `export`, then `run`.

A game without its data says so to the player (`Fern::showAlert`) and leaves with 2.

## Open items

- The pack holds the shaders of every backend, under a percent of a game. One per target waits for another
  reason to cook by target.
- The cook stops the editor for its time and writes the whole pack anew.
- What a game leaves out, as the files stand now, needs a registry of what each file names.
- The libraries of the SDK have one configuration, whatever the game is built in.
