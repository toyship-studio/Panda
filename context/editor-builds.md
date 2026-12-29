# Builds of a project

`Project/Build/ProjectBuilds` builds the two things a project makes: the library of its scripts, which is
the inner loop and has a panel (`UI/Panels/BuildPanel`), and its game, which is a task with choices and a
result and has a window (`UI/ExportWindow`). What goes into a game: `export.md`.

## Rules

- **A builder is a build system, not a language** (`ProjectBuilder`): `CMakeBuilder`, and `SwiftBuilder`
  with the tools of Swift. A language names its own in `language.json`, and no code of the editor names a
  language. A builder says the steps of a build, `ProjectBuilds` runs them and knows no more.
- **What the editor runs, a person runs.** A builder calls the tool of the project on the files of the
  project, in the folder the tool takes by itself: a shell and the editor go on with one build.
- **A project reaches the SDK by one path, `.Panda/sdk`**: a link the editor makes when it opens the project
  and before a build. So no file of a project names a folder of a machine, and every tool reads it, not only
  one that has variables. A real folder there is an SDK the project brings, and stays.
- One build at a time, on a worker of PandaAsync; its lines are collected once a frame. It is canceled at
  the next line of the program that runs.
- What is missing before the first step is a line of the output and a failed build: one way for the panel,
  the window, a command and a tool.
- What is built is chosen once and belongs to the builds: all four ask `start(kind, action)`.
- The scope is the open project, never the engine.
- **A build folder remembers what it was made with** (`BuildStamp`): the place of the project, the editor, the
  SDK, the toolchain. With another one it is made again: no build system sees all of these changes, and some
  mix the two. The scripts of such a folder count as behind.

## The scripts

- The library goes to `Scripts/<Name>/bin`, whatever built it, and loads at once, or at Stop when the game
  plays.
- cmake builds `Scripts/<Name>` in `cmake-build-<config>` there. **Every project of cmake has the same
  `CMakeLists.txt` of the scripts**, whatever its language: one call of `panda_add_scripts`, which reads the
  language and the folders from `.Panda/project.json` (`bindings.md`).
- **What cmake builds for a project is position-independent code** (`PandaSDK.cmake`): a library a project
  adds is linked into the library of the scripts, and only some systems make such code by themselves. A
  library added on one of them builds on the others.
- A project in Swift is one package, built by `swift build`; no cmake is asked for anywhere in it.
- **There is no Configure**: a folder is configured when it is made, and its own build does it again when its
  files ask.
- **The toolchain is the machine's**, a section of `settings.json`: the cmake, the generator, the
  compilers, the program of each language. Empty means the default. A name is resolved to a file in the usual
  folders too, because a GUI application does not inherit the PATH of the shell.

## The game

- Two steps: **cook** (`export.md`), on the main thread, and **build**.
- The platforms are those of the machine: macOS and iOS on a Mac, Windows, Linux. The build folder is
  `Export/build/<platform>-<config>`.
- **iOS is one platform and one project**, built for a device here and for a device or the simulator in Xcode.
  So nothing asks which of the two when it configures: the folder of the libraries (`lib/ios`,
  `lib/ios-simulator`) and the platform cargo and zig are told are settings Xcode fills at the build.
- `Export/` is the user's: `main`, the icon, the identifier. How a game is put together is not: that is
  `panda_add_game` of the SDK (`PandaGame.cmake`), or the package of the engine in Swift, so a new SDK
  improves it in every project.
- **The scripts are in a game by the file that builds their library.** cmake includes the `CMakeLists.txt` of
  the scripts with `PANDA_GAME` set, in Swift the game is a product of the same package. What the scripts are
  linked with is written once.
- **The data is one folder, copied as it is**: next to the program, or a resource of an application, which
  Xcode copies and signs. A build knows nothing of what is in it.
- **cmake makes a project of an IDE before every build**: it lists its sources as it was generated, and one
  added since would fail the link. What was chosen in Xcode lives in that build folder
  (`panda_keep_xcode_choice`), so another toolchain cleans it and does not remove it.
- **The Xcode project of Swift is a file of the project**, with a scheme for the scripts and one for the game.
  An export only builds it, and what is chosen in Xcode is in version control, the team of the developer
  with it.
- A dynamic library the scripts need is not copied into a game by cmake: it does not say on every platform
  which of them a target needs at run time. The project does it in `Export/`. A package of Swift brings its
  own.
- **The window keeps nothing of its own.** It shows what the builds and the files say — the run, the
  game on disk, `report.json` of the last cook — so it can be closed during an export. The platform and
  the configuration are of the session, not of the project: they are the machine's.
- It is not a page of the settings: settings are forms over files, an export is a run with a result.

## Rejected

- Commands of a build as text in `language.json`: where a product lies, what of it is copied and when a
  folder is stale are code.
- A project of Xcode next to one cmake makes: two descriptions of one game.
- A build system of our own.
