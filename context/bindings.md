# Other languages

A project is written in one language. C++ is the default and needs nothing of this document. The SDK may
be packaged for C, Swift, Rust and Zig, and a project in one of them has all that a project in C++ has.
Neither the engine nor the editor knows a language: each comes through a C ABI written from a description
of the C++ API. For users: `PandaSDK/docs/reference/languages/`.

- **One language per project**, `"language"` of `.Panda/project.json`. An interface in Swift in a game in
  C++ is not built.
- **Free when off.** `PANDA_SDK_LANGUAGES` lists the languages a package is built for, none by default.
  Without it no rule is read and no Python, Clang or compiler of a language is looked for. An editor offers
  the languages its SDK has.

## Where it lives

| | |
|---|---|
| `PandaUI/bindings` | the mechanism, free of the engine: the description (`api/`), the C ABI (`c/`), a generator per language. Each folder says its contract in its `README.md` |
| `PandaSDK/bindings` | the game API by the same steps: the rules, the C library `CBamboo`, what a script is in Swift and Rust, written by hand, and the engine as a package of Swift |
| `Modules/<Module>/sdk/bindings.json` | the rules of the API of a module |
| `PandaSDK/languages/<id>` | a language of projects: what the editor reads, what a new project has of the language, how cmake builds it |
| `PandaSDK/template` | what a new project begins with in every language: the assets, the rules for an agent |
| `PandaSDK/cmake` | the functions a project of cmake is built by, the same for every language (`editor-builds.md`) |

Zig has no generator: it reads the headers of C by itself.

## A script class

- A library of scripts is the same thing for the engine in every language: the tables and
  `SCRIPT_ABI_VERSION` did not change.
- `CBamboo/Scripts.h` describes a class in C: its fields, how it is made, its methods. The ids of fields are
  made as in C++, so worlds and the inspector do not tell the language.
- The library defines `pandaRegisterScripts`, and the SDK calls it once after everything is loaded. The build
  writes it for C and Swift, a macro for Rust, a list for Zig.
- **The script of another entity is found by the language** (`EntityAPI::getScript` of C++). The C ABI gives
  the scripts of an entity one at a time (`bamboo_script_at`), and an instance says its class the way of its
  language: an object in Swift, its type at its head in Rust and in Zig, the name of its class in C. So a
  class a script derives from can be asked for where the language has one, and the library keeps no second
  notion of a class.
- **In Rust a script is held by one at a time**: a method that runs holds it, and so does what `get_script`
  gave. Whoever asks meanwhile gets nothing, the engine included. It is the rule of the language for a
  `&mut`, kept at run time. The log says so the first time it happens in a run: without a word a `None`
  reads as an entity that has no such script.

## A folder of a language

- `language.json`: the title, the extensions of the sources, the other files that ask for a build, how a
  script class looks in a source, what builds a project, the tool it needs.
- **`template/`: the files of a project that depend on the language**, where they lie in the project. What is the
  same in every language lies once, in `PandaSDK/template`, the same way. New Project copies the two folders and
  puts the name in place of `___PROJECTNAME___`; nothing is composed. A file the languages of cmake alone share is
  in the template of each: packaging the SDK compares them (`check_project_templates.cmake`).
- `language.cmake`: one function that makes the sources a part of a target. It serves the script library and
  the game alike. Swift has none: cmake does not build it.
- **No path of a machine is in a file of a project**: the tools of a language read the SDK through `.Panda/sdk`.
- Swift modules and Rust crates go into the package as sources: a compiled Swift module fits one version of
  the compiler.

## Packages of a language

- **The manifest is the user's**: `Package.swift`, `Cargo.toml`, `build.zig`. A package is added there and
  nowhere else, and it is in the editor and in the game.
- cargo and zig make one static library of everything, and cmake links it whole: a script registers itself, and
  nothing names it.
- **A static library does not say what it needs of the system**: that is named in
  `Scripts/<Name>/CMakeLists.txt`, the same in every language of cmake.

## Swift

- **The engine is a package like any other** (`bindings/swift-panda` of the SDK): the modules as sources over the
  libraries of the SDK. A project depends on it by path, so `swift build` and Xcode build its scripts and its
  game with nothing of ours in between.
- **The Xcode project is a file of the template**, because a package cannot be an application of Apple. It adds
  to the package what an application has: the identifier, the icon, the signing, the data.
- **What the scheme Scripts does for the editor is a script of the SDK**
  (`package/give_scripts_to_editor.sh`), and the project has the call alone: a project stays with its user, a
  script of the SDK is replaced with the editor. It signs the library too: Xcode does not, and Apple silicon
  loads no code without a signature.
- **A package cannot tell a device from the simulator**, and the SDK has libraries for each: the Xcode project
  says where they are, the package names them.
- **What nothing names, a linker leaves out**: the entry of the script library and the function that registers
  the scripts are named by the module `CBamboo` of the package, `ScriptsLink.cpp` for cmake.
- The scripts of a project are found by a plugin of the package, so Xcode and `swift build` build the same thing
  the editor does.
- **The flags of the linker of a package reach whoever links it.** `-ObjC`, which a static framework with a
  category asks for, is therefore for a project to add: for all of them it would pull the windows of Fern into
  the script library.
- Two build systems come with Swift, `native` and `swiftbuild`, and lay products out in their own ways: where a
  product is, `swift build --show-bin-path` says.

## When the API grows

Most of a growing API costs nothing. What does cost stops the build that has the languages, with the name of
the member and the reason.

| What changed | What it asks |
|---|---|
| a method, a constant, a function with known types; a virtual method of `View` | nothing: package again |
| a public header | a line in `headers` of the rules, or in `exclude` with the reason |
| a type | mostly nothing. A class held by reference goes to `objects`, a value with more than fields to `values`, a number that names a thing to `handles`, a lent object to `borrowed` |
| a module with an API for scripts | its own `bindings.json` |
| a signature with a type without a rule | the first that fits: known types in its place, a rule for the type, `exclude` |
| a name in Swift that is not that of UIKit | a line of `names`; a setter needs its getter |
| a virtual method of `Bamboo::Script`, a type of a field | by hand in the script model of each language |
| a convention of the C ABI | `abi.version` of both rules, the adapter, every generator |
| the shape of the description | `FORMAT_VERSION` and each generator |

The keys of the rules and how a type crosses: `PandaUI/bindings/api/README.md`.

- **The everyday build sees none of this.** The rules alone are checked in seconds, without the compiler of
  any language: a tree of its own with `-DPANDA_SDK_LANGUAGES=c`, target `BambooApiDescription`. CI checks the
  rest (`languages.yml`).
- A new part of the API gets its checks in the tours.

## Checks

- `python3 PandaUI/bindings/check.py` checks the mechanism, after a change of it or of the headers.
- **The tours** (`PandaTests/Languages`) hold the whole API: one world with a script per part, written in each
  language, with the same names of checks. A line that differs between two languages is a fault of the
  bindings; one that fails in all is the engine's. They run in Play, in the exported game and on the iOS
  simulator.
- That a tour calls everything is measured (`PANDAUI_BINDINGS_TRACE`), not believed.
- **Each tour has a library that is not of the engine**, added as its language adds one, and a check that
  calls it: what a project adds is in the library the editor loads and in every game. In Swift it is a
  package that reads a file of its own.
- The code on the pages of the languages is compiled again after a change of a generator.
- Linux finds what macOS hides: the order of archives on a link line, code that is not position-independent.
  MinGW with Wine is the nearest thing to Windows; it is not a toolchain of the engine.

## Limits

- What stays in C++ is named in the rules with its reason: the host of windows, templates, a layout of
  one's own for a collection or for a container (the layouts of the library are chosen in every
  language), a view that takes typed text.
- A virtual method of a view of one's own in Swift or Rust is always a call there and back, `update` every
  frame.
- A refused call returns zero in C and Zig, is caught in Rust, and stops the process in Swift: in Play, the
  editor.
- Never run: MSVC, Direct3D 11 and Swift on Windows; a phone in the hand.
- Zig has the C form of the API and is written for one version of Zig (0.17).

## What is ahead

Each is a decision to take first:

1. Windows by MSVC with the tours.
2. The classes that stay in C++: a layout of one's own (of a collection, of a container), typed text.
3. A language as a part a released SDK is given, without building the engine.
4. A Zig module with names of its own.
5. A safe reload and a safe refused call in Swift.
6. The resources of a package of Swift in the editor on Linux. The Foundation of Linux finds the bundle of a
   class beside the program, wherever the library of the class lies, so a package that asks for its files
   (`Bundle.module`) stops the editor in Play. In a game they are found. No place of the files helps: the
   way out is another Foundation, or the variable a package reads in a debug build alone
   (`PACKAGE_RESOURCE_BUNDLE_PATH`).
