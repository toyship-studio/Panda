# Other languages

A project is written in one language. C++ is the default and needs nothing of this document;
the SDK may be packaged for others — C, Swift, Rust and Zig are there — and a project in one of
them has what a project in C++ has: scripts with their life cycle, fields in the inspector and
in the worlds, the whole game API, the interface, Play in the editor and an exported game on
every platform a game is built for. A language reaches the engine through a C ABI written from
a description of the C++ API; no language is known to the engine, to the editor or to another
language.

The place of this in the product is the author's decision: `vision.md` names C++ as the language
of game logic. Nothing here changes what a project in C++ is or how it is built.

What a user reads is `PandaSDK/docs/reference/languages/`: `index.md`, `c.md`, `swift.md`, `rust.md`,
`zig.md`. The code of the pages of Start and Guide stands in every language.

## Where it lives

- **`PandaUI/bindings`** — the mechanism, inside the library and independent of the engine: the
  extraction of the description of an API (`api/`), the generator of the C ABI (`c/`), a
  generator per language (`swift/`, `rust/`), and the steps as CMake functions
  (`cmake/Bindings.cmake`, `<language>/Generate.cmake`). Its contract — the format of the
  description, what is exported and why a member is not, the conventions of the C ABI, the shape
  of a Swift module and of a Rust crate, how a language is added — is
  `PandaUI/bindings/README.md`. It is not repeated here.
- **`PandaSDK/bindings`** — the game API made by the same steps: `rules.json` and the rules of
  the SDK parts of the modules (`Modules/<Module>/sdk/bindings.json`) give `Bamboo.api.json`,
  the library `CBamboo` and, per language, the module of the game API (`swift/`, `rust/`). What
  a script and its fields are is written by hand once per language over one protocol of C
  (`c/include/CBamboo/Scripts.h`): `swift/Sources/Script.swift`, `rust/crate/src/script.rs`.
- **`PandaSDK/languages/<id>`** — a language of projects, a folder each (`cpp`, `c`, `swift`,
  `rust`, `zig`): what the editor reads of it, how a project in it is built, what a new project
  in it is given (below). A language that reads the headers of C itself has this folder and
  nothing in the two above: Zig is `languages/zig`, with what a script is in it
  (`panda.zig`, `library.zig`).
- **`PandaSDK/cmake/PandaScripts.cmake`** — the functions a project is built with, the same for
  every language: `panda_add_scripts`, `panda_target_scripts`.
- **The editor** — `Project/System/ProjectLanguages` (the languages of the SDK it runs with),
  `ProjectCreator` (a new project in a language), `ProjectLoader` (which sources ask for a
  build, where a script class is declared), the New Project form, the `create_project` tool.

## One language per project

`"language"` of `.Panda/project.json` names it; a project without the key is in C++. Everything
the project compiles is in that language: an interface in Swift inside a game in C++ is not a
thing the SDK builds. The `language.cmake` of a language takes the sources of that language
alone, and the C++ that stands between such a project and the engine is the SDK's own
(`PandaScripts.cpp`, `languages/c/PandaScript.c`), not a file of the project.

## Opt-in, and free when off

- `PANDA_SDK_LANGUAGES` (a cache variable of the root `CMakeLists.txt`, and the environment
  variable of the same name for `scripts/build_panda_sdk_*.sh`) lists the languages the SDK is
  packaged for besides C++: `c;swift;rust;zig`, or `all`. Empty, the default: `PandaUI/bindings`
  and `PandaSDK/bindings` are not read, and no Python, no Clang for the extraction, no Swift, no
  cargo and no zig is looked for.
- `languages/cpp` is in every package. A project in C++ has its own `CMakeLists.txt` (the
  template of that folder), finds the same `PandaSDK::PandaSDK` and meets nothing of the others.
- A function of a language asks for its tools when a project calls it, never before.
- An editor offers the languages its SDK has, so a release offers what its SDK was packaged
  with: a build without `PANDA_SDK_LANGUAGES` shows C++ alone.

## A script class of another language

The tables between the engine and a script library — `ScriptHostApi`, `ScriptPluginApi`,
`SCRIPT_ABI_VERSION` — are what they were: a script library of a project in Swift is, for the
engine, a script library. What was added is on the side of the library, in the PandaSDK:

- `Bamboo::ScriptRegistry::registerScriptClass(ScriptClass)` takes a class the caller describes
  itself: `instantiateFunc` makes its instance and `assignField` writes its fields, where a C++
  class has members at offsets. The ids of the fields are made as those of a C++ class
  (`makeStableFieldHandle`), so the manifest, the worlds and the inspector do not tell the
  language of a class.
- `CBamboo/Scripts.h` is that in C: `BBScriptClass` — the name, the order, the fields
  (`BBScriptField`: name, type, list, kind), `create`, `destroy`, `assign` and the table of the
  methods (`BBScriptMethods`, which the description writes from the virtual methods of
  `Bamboo::Script`: a `protocol` of the rules) — registered by `bamboo_script_class_register`.
  A value of a field crosses as four bytes: an int32, a float or the number of a handle.
  `bamboo_script_class_size` lets a language that cannot read the header (Rust) check that its
  copy of the structure is the one of the library.
- Registration. A C++ class registers itself as the library is loaded (`REGISTER_SCRIPT`). A
  library of another language defines one function, `void pandaRegisterScripts(void)`;
  `PandaScripts.cpp` — compiled into every such library — names it to the SDK at load
  (`Bamboo::setScriptRegistration`), and `pandaLoadScriptBundle` calls it once, on the main
  thread, after everything the library runs at load has run.

Who writes `pandaRegisterScripts`:

| Language | A script is | The function is written by |
| --- | --- | --- |
| C | a structure described with `PANDA_SCRIPT` (`languages/c/include/PandaScript.h`) | the build: `languages/c/Scripts.cmake` reads the sources for `PANDA_SCRIPT(Name)` |
| Swift | a class that derives from `Script`, or from a script of the project | the build: `languages/swift/Scripts.cmake` reads the sources for `class Name: Base` and follows the bases from `Script` down |
| Rust | a structure that implements `Script`, described with `script!` | the macro `bamboo::scripts![…]` of the root of the crate, which lists the scripts |
| Zig | a structure that `scripts` of `src/root.zig` lists; `pub const fields` names what it publishes | `languages/zig/library.zig`, the root of the library the build of the project compiles: it reads the list at compile time, where a script that is not as the engine needs it does not compile |

The sources are read as text, strings and comments left out; a list is written again when a
source changes.

## A language of projects

`PandaSDK/languages/<id>/`:

- **`language.json`** — what the editor reads: `title` (as the form shows it), `extensions` (the
  sources: a file of one that is newer than the script library asks for a build), `buildFiles`
  (other files that do, from the root of a project, `___PROJECTNAME___` standing for its name:
  the `Cargo.toml`s, a `build.zig`), `scriptClass` (a regular expression whose first group is
  the name of a script where the sources declare one: the link from a script in the inspector
  to its file), `tool` and `toolHint` (a program the language needs besides the C++ toolchain,
  and what to say when it is not on the machine).
- **`language.cmake`** — defines `_panda_<id>_scripts(<target> <directory>)`: makes the sources
  of `<directory>` a part of `<target>`. Called for the script library of a project and for the
  game of an export alike. It hands its sources to `panda_scripts_show_sources`: a project of an
  IDE lists them, also where the build calls the compiler of the language itself. A language
  besides C++ ends with `panda_scripts_link_c_api(<target> <id>)`: `PandaSDK::CBamboo`,
  `PandaSDK::CPandaUI` and `PandaScripts.cpp`.
- **`template/`** — laid over the template of the editor
  (`PandaEditor/resources/Templates/GameProject`) when a project is made: the script folder with
  its `CMakeLists.txt`, the first script, `Scripts/___PROJECTNAME___/AGENTS.md` (how a script is
  written in the language, for an agent) and what the language server of the language reads
  (`.clangd`; `.sourcekit-lsp/config.json`; a root `Cargo.toml`; a root `build.zig`). A file of
  it replaces the one of the editor; a `.gitignore` adds its lines to the list that is there —
  what the tools of the language write. The names in the files and in the paths are replaced:
  `___PROJECTNAME___`, `___LANGUAGE___` (the id), `___LANGUAGE_TITLE___`,
  `___BUNDLE_IDENTIFIER___`, `___VERSION___`. Nothing of a language is in the template of the
  editor: its `AGENTS.md`, its skills and its `Export/CMakeLists.txt` are the same for all.

A project is built by two functions, whatever its language:

```cmake
panda_add_scripts(<target> LANGUAGE <id> [DIRECTORY <dir>])      # Scripts/<Name>/CMakeLists.txt
panda_target_scripts(<target> LANGUAGE <id> DIRECTORY <dir>)     # Export/CMakeLists.txt
```

The first makes the script library the editor loads (`Scripts/<Name>/bin`, the entry
`pandaLoadScriptBundle` kept by the linker); the second makes the same sources a part of the
game. `Export/CMakeLists.txt` of a project reads `"language"` from `.Panda/project.json` itself,
so the export of a project is one file for every language. A project in C++ keeps a
`CMakeLists.txt` of its own for its script library — a file the project owns and extends — and
its export goes through `panda_target_scripts` like the others.

How each language builds:

- **C** — `src/**/*.c`, C11, with `PandaScript.h` and `PandaScript.c` of the language folder.
- **Swift** — `src/**/*.swift` as one module, with the modules `Bamboo` and `PandaUI` compiled
  from the sources of the package by the compiler of the machine (a compiled Swift module is of
  one compiler version). `swiftc` runs in custom commands (`PandaUISwift.cmake`), so any
  generator builds it. The build writes `swift/compile_commands.json` into its tree for
  SourceKit-LSP. `swiftc` is told the platform of the tree (`-target`, `-sdk`): macOS and iOS
  with the compiler of Xcode; on Linux a toolchain of swift.org, where what holds Swift is
  linked by the `ld.lld` of that toolchain and a program carries the runtime inside it (a
  script library takes the shared one); on Windows the import libraries and the start file of
  the toolchain.
- **Rust** — the crate `Scripts/<Name>` (a static library named `scripts`), built by cargo and
  linked. The crates `bamboo` and `pandaui` of the package are copied into `Scripts/<Name>/sdk/`
  at configure — written only where they differ — and the manifest names them by path: no path
  of a machine is in a file of the project, and rust-analyzer finds them where cargo does. The
  root `Cargo.toml` of a project is a workspace of that one crate. Cargo is told the target of
  the tree (`aarch64-apple-ios`, `aarch64-apple-ios-sim`, the Windows target of the compiler
  the game is linked by), and needs the standard library of that target (`rustup target add`).
- **Zig** — the project is a Zig package: `build.zig` at its root, where `zig build` and a Zig
  language server look for one (`language.cmake` finds it as zig does, in the folder of the
  scripts or above), the sources in `Scripts/<Name>/src`. `zig build` makes a static library
  named `scripts`, which is linked. The language has no generator: Zig translates the headers of
  the C ABI as a step of that build (`panda.h`), and a script calls the C form of the API
  (`panda.c`). The Zig of the SDK is written into `Scripts/<Name>/sdk/` at configure, only where
  it differs: `panda_build.zig` (from `panda_build.zig.in`, with the place of the SDK and of the
  scripts in it: the modules `c`, `panda`, the sources of the project, `library.zig` as the
  root, and a step `check`), `panda.zig`, `library.zig`, `panda.h`. The `build.zig` of the
  project imports that build: no path of a machine is in a file the project keeps, and the
  whole package is inside the project — a Zig language server resolves a module of the package
  and what it imports, and does not for a module whose source is outside of it. The library
  carries what it needs of the compiler runtime, as it is linked by the toolchain of the
  engine. Written for Zig 0.17 — the language changes between its versions, and the build
  refuses another. Zig is told the target of the tree and builds for every platform from any
  machine. What the C form costs a caller in Zig the module takes back: `panda.call` gives a
  text or a list as one value where the header takes a pointer and a count, and `panda.as` is
  the cast both ways — a reference as one to a base class (the macro of the header that does it
  in C is not something Zig translates), and a reference to the class everything is derived
  from as one to a derived class, null when the object is not of it. What `library.zig` and
  `panda.as` work out at compile time grows with the project and with the API, and they tell
  the compiler how long that may take.

## The package

`PANDA_SDK_LANGUAGES=all scripts/build_panda_sdk_release.sh` (any tree configured with
`-DPANDA_SDK_LANGUAGES=…`) packages, besides the usual:

```
PandaSDK/
  languages/<id>/                      language.json, language.cmake, template/, the sources of the language
  bindings/PandaUI.api.json            the descriptions of the API
  bindings/Bamboo.api.json
  bindings/swift/{PandaUI,Bamboo}/     the sources of the Swift modules (swift)
  bindings/rust/{pandaui,bamboo}/      the Rust crates (rust)
  include/CPandaUI/, include/CBamboo/  the C ABI: the headers and the module maps
  lib/<platform>/libCPandaUI.a, libCBamboo.a      PandaSDK::CPandaUI, PandaSDK::CBamboo
  lib/cmake/PandaSDK/PandaScripts.cmake, PandaScripts.cpp
```

- A project uses the package as it is: nothing is extracted or generated again.
- Where the tree has the compiler of a language, what it packages was compiled first: the Swift
  modules by `swiftc`, the Rust crates by `cargo check`. Without the compiler the sources are
  packaged as written. The module of Zig is compiled with a project only.
- A tree configured without a language packages none of its parts and takes out what an earlier
  package had: a header and a library of another build are not left to be linked. The parts the
  platforms share are the desktop tree's to take out; a phone tree packages after it — with the
  languages it writes the same parts and adds the C libraries of its platform
  (`lib/ios-simulator`, `lib/ios-device`), without them it leaves what is there. The SDK
  scripts give `PANDA_SDK_LANGUAGES` to every tree they build, so a package has a language for
  all of its platforms; where a platform lacks the C libraries, `panda_scripts_link_c_api` says
  how to package them.
- The C libraries are static: a game has one copy of PandaUI and of the SDK, and the adapters
  are linked with them.
- The editor embeds the package as it is (`cmake/sync_panda_sdk.cmake`).

## The editor

- The languages are the folders of `languages/` of its SDK (`ProjectLanguages`), C++ first.
- New Project has a **Language** row (shown when the SDK has more than one); a language whose
  `tool` is not found says so under it — the project is still made, and the build says the same.
  `create_project` of the MCP server takes `language`; `status` names the languages and the
  language of the open project.
- `ProjectCreator` copies the template of the editor and lays the `template/` of the language
  over it (a `.gitignore` of it adds to the one there). The language is written into
  `.Panda/project.json`.
- A project of a language the SDK is not packaged for opens: its worlds and assets are edited,
  and the log says why its scripts are not built.
- Build, Play (which builds when a source is newer than the library), the reload of a rebuilt
  library, the manifest, the fields in the inspector, the cook and the export are the ones of a
  project in C++: nothing in them asks for the language.

## When the API grows

The C ABI and the modules of the languages are written from the headers by every build of the
SDK that has the languages. Most of a growing API so costs the languages nothing, and what
does cost something stops that build with the name of the member and the reason: no language
is left without a part of the API because nobody remembered it. What a change asks:

| What changed | What it asks |
| --- | --- |
| A method, a property, a constant or a function of an exported class or namespace, written with types that have rules | Nothing: it is in the C ABI and in every language once the SDK is packaged again. |
| A member removed or renamed | Nothing of the bindings. A line of the rules that named it stops the build until it is taken out; the code of a project changes as that of a project in C++ does. |
| A public header | A line of the rules of its library: `headers`, or `exclude` with the reason. |
| A type an exported header declares | Mostly nothing: an enum, a structure of public fields and a class of static functions are taken for what they are. A class held by reference is named in `objects`, a value that is more than its fields in `values`, a number that names a thing the engine keeps in `handles`, an object the engine owns and lends in `borrowed`. |
| A module of the engine with an API for scripts | A rules file of its own, `Modules/<Module>/sdk/bindings.json` — its headers, its handles —, joined to the rules of the game API. |
| A signature with a type that has no rule | A decision, the first that fits: write the member with types that have rules — a point and a transform of the library where the code had a vector and a matrix of GLM —, which is the better C++ API too; give the type a rule (`api/extract.py`, the adapter in `c/generate.py`, its form in each generator); or leave the member out in `exclude`, with what a caller of another language does in its place. |
| A virtual method of `View`, or of a class derived from it (`Control`) | Nothing: an entry of the table in C and Zig, a method to override in Swift — a property, where it is the setter of one —, a method of the trait in Rust. |
| A member of PandaUI whose name in Swift would not be the one of UIKit | A line of `names` in `PandaUI/bindings/api/rules.json` (the README of the bindings, "The names of a language"). A setter comes with its getter: Swift has a property only where there are both. |
| A virtual method of `Bamboo::Script` | The entry of `BBScriptMethods` is written by itself. The script model of each language is given the method by hand: `swift/Sources/Script.swift`, `rust/crate/src/script.rs`, `languages/c/PandaScript.c`, `languages/zig/library.zig`. |
| A type of a script field | `BBScriptFieldType` of `CBamboo/Scripts.h` with `c/src/Scripts.cpp`, and the script model of each language: `languages/c/include/PandaScript.h`, `Script.swift`, `script.rs`, `languages/zig/panda.zig`. |
| How something crosses: a convention of the C ABI | `abi.version` of both rules files, the conventions at the top of the header, the adapter, every generator and what is written by hand over the ABI. |
| The shape of the description | `FORMAT_VERSION` of `api/extract.py` and `SUPPORTED_FORMAT` of each generator; a new kind of function the description names is also named to the check that holds the header against it (`described_functions` of `PandaUI/bindings/check.py`). |
| A new version of the tools of a language | The folder of the language: its `language.cmake`, its template, the version its page names. |
| A platform | How the `language.cmake` of each language tells its compiler the target (A language of projects). |

- The everyday build does not see any of this. A tree configured without
  `PANDA_SDK_LANGUAGES` reads no rule, so a header nobody named and a signature without a rule
  are found by the first build with the languages: the job `Languages` of CI
  (`.github/workflows/languages.yml`), which runs for a change of what the languages are made
  of. On Linux it runs every check of the bindings of PandaUI, on macOS all but the one that
  draws with OpenGL, and there it packages the SDK with every language. Started by hand it
  packages the SDK with every language on Windows too, by MSVC: that job joins the changes when
  it has passed once.
- The rules are read in seconds, and without the compiler of any language: in a tree
  configured with `-DPANDA_SDK_LANGUAGES=c` — Python and Clang, nothing else —
  `cmake --build <tree> --target BambooApiDescription` writes the two descriptions from the
  headers and compiles nothing. It stops for a header the rules do not name and for a member
  without a rule, of PandaUI, of the game API and of the modules. The target is built by name,
  and a tree of its own keeps the everyday one as it is: of the bindings the default build of
  a tree configured for a language builds the C form of PandaUI (`CPandaUI`), and not the
  description of the game API. What a generator of one language refuses is found by the build
  with that language.
- The signature of the ABI changes by itself with the functions, and a module of a language
  refuses a library made from another description: after the SDK is packaged again the script
  library of a project is built again, as that of a project in C++ is.
- A new part of the API gets its checks in the tours, in every language, and the measure of
  what the tours call names a function none of them reaches (Checks; what a change asks of the
  tours: `PandaTests/Languages/README.md`, "When the API changes").

## Limits, all known

- What stays C++ alone is named in the rules, each with its reason
  (`PandaUI/bindings/api/rules.json`, `PandaSDK/bindings/rules.json`, the `excluded` of a
  description): the host of the windows and the renderer behind it — what turns the shapes of
  a frame into the calls of a graphics API —, with the function a window asks its host for a
  font by; the templates (`EntityAPI::getScript`, the forms of `Async::run` that take the type
  of a result from a lambda, `makeView`, the animated value `Animated`); a log line as a C
  format; a pointer to a member.
  Nothing else is left out: a header or a member the rules do not name stops the build of the
  SDK (the README of the bindings, "What is exported").
- A project derives from `View` and from every class derived from it in another language — a
  view that draws by itself, takes the events itself and says its own size, a button of one's
  own (the README of the bindings, "A class a caller derives from") —, and overrides every
  virtual method they have, the states of a control among them. Two things are written in C++
  alone (What is ahead): a layout of a collection (`CollectionViewLayout`) and a view of one's
  own that takes typed text (`TextInput`).
- A view of one's own costs more in Swift and Rust than in C and Zig. The table of C leaves a
  method to the class of the library by a null entry, which costs nothing. In Swift an object
  of a class of the library has no table at all, and an instance of a class of the game has
  the one table of Swift, which fills every entry — Swift does not say which methods a class
  overrides —, so each virtual method of such a view is a call into Swift and back: 0.15–0.3
  microseconds on an Apple M-series core, `update` among them, once a frame for every such
  view that is shown. The trait of Rust fills every entry too.
- Windows was never run on a machine of its own. It was looked at from Linux: the SDK with C,
  Rust and Zig, the script libraries and the exported games are built by MinGW, and the games
  play in Wine with OpenGL — those in C++, and the tour in the three languages with every check
  it passes elsewhere. What that leaves: nothing was linked by MSVC, nothing drawn by Direct3D
  11, and the editor was not started; the Windows branch of the Swift build is written by the
  rules of the toolchain, which needs the libraries of MSVC; the library of Zig a game built by
  MSVC takes (`-windows-msvc`) is built on Windows alone: Zig translates the headers of the API
  with the headers of the C library of the target, which another system does not have. Android
  has no export at all (a stub of CMake), for any language.
- A phone is checked as far as a simulator goes: the exported game of every language plays its
  tour on the iOS simulator; for a device it is linked, unsigned, and not run.
- A refused call: C and Zig return zero and the SDK says it in the log once for the method; Rust
  panics and the panic is caught at the method, logged and left; Swift stops the process
  (`fatalError`) — in Play that is the editor, as a crash of a C++ script is. So does a panic of
  Zig.
- Zig has the API in the form of C: no module with the names of the language. Its folder is
  written for one version of Zig (0.17) and has to follow the next.
- A rebuilt script library is loaded as a new image and the earlier one stays in the process;
  for Swift the Objective-C runtime then reports the classes of the module twice ("Class … is
  implemented in both …"). The new code runs.

## Checks

- `python3 PandaUI/bindings/check.py` — the mechanism's own check of the modes, the description,
  the header, a client in Python, the generators and the example screen (the README of the
  bindings). Run after a change of `PandaUI/bindings`, of the public headers the rules export,
  or of the packaging above.
- A language is looked at in a running editor, in a project made in it (`create_project` with
  `language`): `build`, `play`, the log of a script, a `screenshot` of its interface, the fields
  of a script in the inspector, then `export` cook, `build` with `target: "export"` and
  `export` run.
- The examples of the pages of the languages in `PandaSDK/docs` are code that was compiled:
  after a change of a generator or of the script model of a language they are compiled again in
  a project of that language.
- On Linux the tour below is run by the editor of that system, in Play and as the game it
  exports. Its windows are X11: a machine without a screen gives them a virtual one, and a
  software renderer needs the longer `PANDA_CHECK_TIMEOUT`. That run finds what macOS does not
  show: an archive of the engine that is not position-independent, the order of the archives on
  a link line, a CMake script run by itself that names no policy, a tool of the bundle looked
  for under another processor, a target of the export the system did not have.
- The same machine is the nearest thing to a Windows where there is none: MinGW links the
  package, a script library and a game, and Wine plays the game (a check run, `PANDA_CHECK_FRAMES`).
  That run finds what the two systems above do not show: an export of a symbol nothing defines, a
  library of the system the runtime of a language asks for, an option of the linker of ELF.
  MinGW is not a toolchain of the engine: the link line of `Export/CMakeLists.txt` is that of
  MSVC, and the copy that is checked gets one of its own.
- The whole API is held by a tour: one world with a script for every part of the API — the
  application, the fields, the world, the rendering, the input, the physics, the audio, the
  particles, the terrain, the network, the jobs, the interface, and the structures of the API
  member by member — written once per language, in a project of each. The four projects, with
  the tools that play them, compare them and measure them, are the folder `Languages` of
  `PandaTests`, the repository of the tests, checked out next to this one. A part says what
  came of every call (`TOUR physics: a ray finds the floor: ok`), the names of the checks are
  the same in every language, and the last line counts them. A line that differs between two
  languages is a difference between their bindings; a check that fails in all of them is the
  engine's. What takes a person — a press, a key, the wheel — the tour does itself with the
  events a window is given. It is run in Play, in the exported game and on the iOS simulator
  after a change of the bindings, of a generator, of the script model of a language or of the
  API itself, and a new part of the API gets its checks there, in every language.
- That a tour uses the whole API is measured, not assumed. The script library of a tour is
  linked with the C ABI built to say what is called (`PANDAUI_BINDINGS_TRACE`, the README of
  the bindings), the tour is run, and the names it wrote are held against the functions the two
  headers declare — for Swift and Rust against the functions their modules name. A function
  that is left is one of three: what only a person starts (the second window, the tour from its
  start, the button that quits — a run that presses those calls them too), what belongs to
  another language (the size of a script class is asked by the runtime of Rust alone), or code
  of a module that no member of it runs (in Swift and Rust the fields of a structure the engine
  only ever gives are written by nothing). A new function of the API that no tour calls shows
  as a fourth kind, and gets its check.

## What is ahead

Not started, and each a decision to take first:

1. **Windows, run**: a machine or a CI job that packages the SDK with the languages by MSVC,
   builds a project of each — Swift among them — and runs its tour with Direct3D 11.
2. **The other classes a project derives from**: a layout of a collection
   (`CollectionViewLayout`: the generators of Swift and Rust have no form for a class whose
   methods are not given the object), and what a view adds to `View` by a second base class —
   typed text (`TextInput`).
3. **Language packages of the SDK**: a language as a part a released SDK is given without
   rebuilding the engine. Today it is in the package only when the package was built with it
   (the field `languages` of the `Release` workflow).
4. **Another language** is a folder of `PandaUI/bindings` (its generator), a folder of
   `PandaSDK/bindings` (what a script is in it) and a folder of `PandaSDK/languages` — nothing
   of the existing ones changes. A language that reads the headers of C needs the last one
   alone: Zig was added so.
5. **Zig with its own names**: a generator of a Zig module over the description, as Swift and
   Rust have one, in place of the C form of the API.
6. **A reload of a Swift module that is safe**, and a refused call in Swift that does not stop
   the editor.
