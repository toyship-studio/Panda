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
| `PandaSDK/bindings` | the game API by the same steps: the rules, the C library `CBamboo`, and what a script is in Swift and Rust, written by hand |
| `Modules/<Module>/sdk/bindings.json` | the rules of the API of a module |
| `PandaSDK/languages/<id>` | a language of projects: what the editor reads, how it is built, what a new project gets |
| `PandaSDK/cmake/PandaScripts.cmake` | the function a project adds its scripts by, the same for all (`editor-builds.md`) |

Zig has no generator: it reads the headers of C by itself.

## A script class

- A library of scripts is the same thing for the engine in every language: the tables and
  `SCRIPT_ABI_VERSION` did not change.
- `CBamboo/Scripts.h` describes a class in C: its fields, how it is made, its methods. The ids of fields are
  made as in C++, so worlds and the inspector do not tell the language.
- The library defines `pandaRegisterScripts`, and the SDK calls it once after everything is loaded. The build
  writes it for C and Swift, a macro for Rust, a list for Zig.

## A folder of a language

- `language.json`: the title, the extensions of the sources, the other files that ask for a build, how a
  script class looks in a source, the tool it needs.
- `language.cmake`: one function that makes the sources a part of a target. It serves the script library and
  the game alike.
- `template/`: laid over the template of the editor: the sources, and the manifest the tools of the language
  look for at the root. What serves every language is in the template of the editor alone, one file for all:
  `Scripts/<Name>/CMakeLists.txt`, `.gitignore`.
- **No path of a machine is in a file of a project.** What a language server must see is copied into
  `Scripts/<Name>/sdk/` at configure, only where it differs.
- Swift modules and Rust crates go into the package as sources: a compiled Swift module fits one version of
  the compiler.

## Packages of a language

- **The manifest is the user's**: `Package.swift`, `Cargo.toml`, `build.zig`. A package is added there and
  nowhere else, and it is in the editor and in the game.
- cargo and zig make one static library of everything. SwiftPM leaves beside the library what the packages
  come with, and what that is, is known only after its build: `languages/swift/Link.cmake` then writes the
  arguments of the link, `PandaGameFiles.cmake` puts frameworks, dynamic libraries and resources into the
  game.
- **SwiftPM is asked at every build**, and no list of sources is kept: it knows what has changed.
- **Its two build systems write into a package where its resources are**: `native` beside the executable,
  `swiftbuild` in `Resources/` of an application. So a game for macOS is built by `swiftbuild` and everything
  else by `native`: a library `swiftbuild` made finds no resource in the editor and stops it, and the tool of
  a plugin is not built for iOS.
- **The library is linked whole**, or a conformance or a category nothing names is lost. So is a static
  library of a package that has any, and no other: `-ObjC` would act on the whole link and pull the windows
  of Fern into the script library.
- **`swiftbuild` is told an architecture, not a triple**: of a triple it takes no notice and builds a release
  for both kinds of a Mac. Its library holds the static libraries of the packages twice, so the library that
  is linked is made of the objects beside it.
- **A static library does not say what it needs of the system**: that is named in
  `Scripts/<Name>/CMakeLists.txt`, the same in every language. On Apple clang and swiftc leave the name in
  the object, so Swift seldom asks for it there.
- The scripts of a Swift project are found by a plugin of the package `Panda`, not by cmake: Xcode and
  `swift build` build the same thing the editor does.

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
- The code on the pages of the languages is compiled again after a change of a generator.
- Linux finds what macOS hides: the order of archives on a link line, code that is not position-independent.
  MinGW with Wine is the nearest thing to Windows; it is not a toolchain of the engine.

## Limits

- What stays in C++ is named in the rules with its reason: the host of windows, templates, a layout of a
  collection, a view that takes typed text.
- A virtual method of a view of one's own in Swift or Rust is always a call there and back, `update` every
  frame.
- A refused call returns zero in C and Zig, is caught in Rust, and stops the process in Swift: in Play, the
  editor.
- Never run: MSVC, Direct3D 11 and Swift on Windows; a phone in the hand.
- Zig has the C form of the API and is written for one version of Zig (0.17).

## What is ahead

Each is a decision to take first:

1. Windows by MSVC with the tours.
2. The two classes that stay in C++: a layout, typed text.
3. A language as a part a released SDK is given, without building the engine.
4. A Zig module with names of its own.
5. A safe reload and a safe refused call in Swift.
6. SwiftPM without `native`: Swift 6.4 calls it deprecated at every build and will remove it. A library made
   by `swiftbuild` looks for the resources of its packages beside itself on Apple and beside the program on
   Linux, so in the editor they are not found: Linux has no answer yet. Whether 6.4 builds the tool of a
   plugin for iOS is to be seen.
