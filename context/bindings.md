# Other languages

How a language other than C++ reaches the engine. The first stage is built: the interface
(PandaUI) has a description of its API that does not depend on a language, a C ABI made from it
and a Swift module over that, and a project written in Swift shows its screens in the window of a
game. The game API (Bamboo) is not reached yet — see "What is ahead".

The place of this in the product is the author's decision: `vision.md` names C++ as the
language of game logic, and nothing here changes what a project in C++ is or how it is built.

## Where it lives

- **`PandaUI/bindings`** — the whole mechanism, inside the library and independent of the
  engine: the extraction of the description (`api/`), the generator of the C ABI and its runtime
  (`c/`, the library `CPandaUI`), a folder per language (`swift/`). Its contract — the format of
  the description, what is exported and why a member is not, the conventions of the C ABI, the
  shape of the Swift module, how a language is added — is `PandaUI/bindings/README.md`. It is
  not repeated here.
- **`PandaSDK`** only packages the result and gives a project its build function:
  `PandaSDK/CMakeLists.txt` ("Other languages"), `PandaRuntime/CMakeLists.txt` (the library),
  `PandaSDK/cmake/languages/<language>.cmake`.

`ScriptHostApi`, `ScriptPluginApi`, the way a `DrawListView` reaches the engine and the renderer
are what they were: a script library of a project in Swift is, for the engine, a script library.

## One language per project

A project is written in one language. Its scripts are C++ (`add_library(… SHARED)` with
`PandaSDK::PandaSDK`, as ever) or another language (the function of that language); an interface
in Swift inside a game in C++ is not a thing the SDK builds. `panda_add_swift_scripts` refuses a
source that is not Swift, and the C++ that stands between a Swift project and the engine is the
SDK's own — written by its function into the build folder, not a file of the project.

## Opt-in, and free when off

- The default build of the engine, of the SDK and of PandaUI knows nothing of this:
  `PANDAUI_BINDINGS` is empty, `PandaUI/bindings` is not read, no Python, no Clang for the
  extraction and no Swift is looked for.
- A project in C++ finds the same `PandaSDK::PandaSDK`. The files of `cmake/languages` are
  always in the package and define one function each; a function asks for its compiler when a
  project calls it, never before.

## The package

`PANDA_SDK_BINDINGS=swift scripts/build_panda_sdk_release.sh` (or `=c`; any tree configured with
`-DPANDAUI_BINDINGS=…`) packages, besides the usual:

```
PandaSDK/
  bindings/PandaUI.api.json            the description of the API
  bindings/swift/PandaUI/*.swift       the sources of the Swift module (swift)
  include/CPandaUI/CPandaUI.h          the C ABI
  include/CPandaUI/module.modulemap    the C module a language imports
  include/CPandaUI/Host.hpp            C++, for the host of an interface
  lib/<platform>/libCPandaUI.a         PandaSDK::CPandaUI
  lib/cmake/PandaSDK/languages/swift.cmake, swift/…
```

- A project uses the package as it is: nothing is extracted or generated again. The Swift module
  is carried as sources, since a compiled Swift module is of one compiler version; the project
  compiles them once into its build folder.
- A tree configured without the bindings packages none of this and takes out what an earlier
  package had: a header and a library made from other headers of PandaUI are not left to be
  linked. The parts the platforms share are the desktop tree's to take out — the phone trees of
  the SDK scripts package after it, without the bindings, and leave them. An editor tree that
  repackages the SDK (`PandaSDKCorePackage`) is such a tree unless it is configured with
  `-DPANDAUI_BINDINGS=…` too.
- `CPandaUI` is packaged static: a game has one copy of PandaUI, and the adapter is linked with
  it.
- The editor embeds the package as it is (`cmake/sync_panda_sdk.cmake`), so its Build and Play
  work for a project in Swift when the package has the bindings.

## A project in Swift

```cmake
cmake_minimum_required(VERSION 3.22)
project(MyGame)
find_package(PandaSDK CONFIG REQUIRED)
file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS src/*.swift)
panda_add_swift_scripts(MyGame
    SOURCES ${SOURCES}
    SCREENS MainMenu=makeMainMenu
)
```

What Swift reaches so far is the interface, so what a project gives the engine is screens. A
screen is a script — the kind a world lists on an entity — that shows, in the window of the game
and while the script lives, the root view a Swift function returns:

```swift
import PandaUI

@MainActor
public func makeMainMenu() -> View { … }
```

`<Script>=<function>` names the script and the function (or a view class made without
arguments); `<Script>` alone is a script named as its function. The function writes
(`PandaSDK/cmake/languages/swift/Screens.cpp.in`) one `Bamboo::Script` per screen: `start()`
takes the view through the C ABI (`CPandaUI::view`, `Host.hpp`) and makes it the root of
`PandaUI::Window::main()`, `shutdown()` takes it away unless the window shows another by then.
The scripts of a game run on the main thread, which is the main actor of Swift.

The library is built into `Scripts/<name>/bin` like any script library, links the Swift runtime
of the system and exports `pandaLoadScriptBundle`. The editor treats `.swift` as a script
source: Play rebuilds when one is newer than the library.

Limits of this stage, all known:

- The module is built by `swiftc` for macOS, one architecture. Not iOS; on Linux and Windows the
  function stops with the reason. (PandaUI itself gives the Swift sources to a project with a
  Swift target of its own on any platform — the README of the bindings.)
- No game API: a Swift project has no entities, input, assets or log. `print` goes to the
  standard output of the process, not to the Output panel.
- A rebuilt script library is loaded as a new image and the earlier one stays in the process;
  for Swift the Objective-C runtime then reports every class of the module twice ("Class … is
  implemented in both …"). The new code runs. A reload that is safe for Swift belongs to the
  stage of the game API.
- The editor's map from a script name to its source (`REGISTER_SCRIPT`) does not see a screen.
- An exported game in Swift is not built.

## Checks

- `python3 PandaUI/bindings/check.py` — the library's own check of the modes, the description,
  the header, a client in Python, the generators and the example screen (the README of the
  bindings). Run after a change of `PandaUI/bindings`, of the public headers the rules export,
  or of the packaging above.
- The game window is looked at in a running editor: a project in Swift whose world has a screen
  script, Play, a press, a picture in the middle of the turn and one after it; Stop in the middle
  of a turn releases the handlers without calling the completion.

## What is ahead

Not started, and each a decision to take first:

1. **A second language** (Rust) as a proof that a generator is added without touching the
   others: `PandaUI/bindings/rust`, `PandaSDK/cmake/languages/rust.cmake`.
2. **Language packages of the SDK**: the bindings of a language as a part a released SDK can be
   given without rebuilding the engine. Today they are in the package only when it was built
   with them.
3. **The editor**: a Languages section, and the language of a project in `.Panda/project.json` —
   one language, by the rule above.
4. **Bamboo**: the game API, the life cycle of a script, an exported game, a reload of the
   module that is safe. Until then a project in another language is an interface.

What the description cannot say yet is listed in the README of the bindings ("What is
exported"): parts of a view handed out by reference (`layout()`, `surface()`), lists of views,
structures that hold a value of a class, virtual methods.
