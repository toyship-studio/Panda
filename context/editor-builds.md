# Builds of a project

`Project/Build/ProjectBuilds` builds both CMake projects of the open project: the scripts, which is
the inner loop and has a panel (`UI/Panels/CMakePanel`), and the exported game, which is a task with
choices and a result and has a window (`UI/ExportWindow`). What goes into a game: `export.md`.

## Rules

- **One flow, one build tree.** The editor runs plain cmake in the folders and with the variables of the
  shell scripts of the project. A tree made by either is built by the other.
- **No presets.** They carried the paths of a machine. The SDK is passed as `PandaSDK_DIR`.
- One build at a time, on a worker of PandaAsync; its lines are collected once a frame. It is canceled
  at the next line of cmake.
- What is built is chosen once and belongs to the builds: the panel, the window, the commands and the
  `build` tool all ask `start(kind, action)`.
- The scope is the open project, never the engine.

## The scripts

- `cmake -S Scripts/<Name> -B Scripts/<Name>/cmake-build-<config>`, then a build. The new library loads
  at once, or at Stop when the game plays. Another language brings its own tools behind the same
  cmake (`bindings.md`).
- A tree is thrown away and made again when it was made in another folder, against another SDK or with
  another toolchain: cmake does not go on with it, or worse, mixes two.
- **The toolchain is the machine's**, a section of `settings.json`: the cmake, the generator, the
  compilers. Empty means the defaults. A name is resolved to a file in the usual folders too, because a
  GUI application does not inherit the PATH of the shell. The tree remembers what it was made with
  (`panda-toolchain.txt`).
- **An updated editor puts its SDK where the old one was**, and its files may be older than what was
  compiled. A tree therefore remembers the version of the editor too, and scripts of another version
  count as behind.

## The export

- Three steps: **cook** (`export.md`), **configure**, **build**. The cook runs on the main thread.
- The targets are those of the machine: macOS, the iOS simulator and iOS devices by Xcode on a Mac,
  Windows by Visual Studio, Linux by makefiles. The tree is `Export/build/<platform>-<config>`.
- The Export project is configured before every build: an IDE project lists its sources when it is
  generated, and a script file added since would fail the link.
- The Export project is the user's: the name, the icon and the signing are its files, and what was
  chosen in Xcode survives.
- **The window keeps nothing of its own.** It shows what the builds and the files say — the run, the
  game on disk, `report.json` of the last cook — so it can be closed during an export. The target and
  the configuration are of the session, not of the project: they are the machine's.
- It is not a page of the settings: settings are forms over files, an export is a run with a result.
