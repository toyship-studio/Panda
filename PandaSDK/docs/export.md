# Exporting a game

A game is two things: the **Export project** of your project (`Export/`, made by cmake into an
Xcode project on a Mac, a Visual Studio one on Windows, makefiles on Linux) and the **cooked
data** it is built with (`.Panda/Cooked/Runtime/`). The editor makes both; you build and ship
the result.

## The steps

1. Open **File → Export Game** (the export button of the toolbar opens the same window).
2. Choose what is exported: the world the game starts in — the **Start World** row; it is the
   same setting as **Settings → Project → World** and as **Set as Start World** in the menu of
   a world file in the Content Browser (`startWorld` of
   `.Panda/project.json`) — the target, which is one of the platforms this machine can build,
   and Debug or Release. The target and the configuration are remembered with the project
   (`.Panda/session.json`).
3. Save. The game is made from the files of the project: an edit that is not saved is not in
   it. The window names the documents that are not saved and has **Save All** next to them.
4. Press **Build**: the editor cooks the data, configures the Export project and builds the
   game. The window shows the three steps and what cmake says.
5. When it is done, the window shows the game: **Show in Folder** opens the folder it is in,
   **Run** starts it. The build folder is `Export/build/<platform>-<debug|release>`
   (`macos-release`, `ios-device-debug`, `windows-debug`, `linux-release`).

To sign and ship the game — or to build it for a device — press **Open in Xcode** (Visual Studio
on Windows): the editor cooks the data, configures the project and opens it in the IDE, with your
scripts in its folder `Scripts`, whatever their language. On Linux the project is makefiles, which
no IDE opens, and the button is not there. **Cook Only** makes the data alone, to see what the game
would carry without building it.

The name of the game, its icon, its bundle identifier and its signing are files of the Export
project (`Export/CMakeLists.txt`, `Export/native/`): the Export Project row of the window shows
the folder. A build for an iPhone or an iPad is signed by the team named at the top of
`Export/CMakeLists.txt` — `GAME_DEVELOPMENT_TEAM`, the Team ID of your Apple account (Xcode →
Settings → Accounts) — under `GAME_BUNDLE_IDENTIFIER`, which must be yours (`Info.plist` takes it
from there: `$(PRODUCT_BUNDLE_IDENTIFIER)`); then **Build** makes the signed game and Xcode
installs it on the device. Release means the code of your game — the scripts and the modules — is
built optimized; the engine libraries are the ones the SDK ships.

The same files say what the game is on an iPhone and an iPad. `XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY`
in `Export/CMakeLists.txt` names the devices the game is made for: `"1,2"` is the iPhone and
the iPad. A game made for the iPhone alone (`"1"`) still starts on an iPad, but as a phone
application — in a window the size of a phone. `UISupportedInterfaceOrientations` in
`Export/native/IOS/Info.plist` names the ways the game may be held: the two landscapes in a
new project. The engine gives the game the whole screen, with no status bar over it, and the
first swipe from an edge of the screen: the system takes its own gesture there (home, the
Dock, the notifications) at the second one. An iPad with iPadOS 26 or later does not turn a
landscape game when it is held upright: it shows the game smaller, in the middle of the
screen, until the iPad is turned back.

The two may be chosen in Xcode instead: **Open in Xcode**, then Signing & Capabilities of the
game. cmake writes the Xcode project anew at every export, and the bundle identifier and the
team chosen in Xcode are taken over from the project it replaces
(`panda_keep_xcode_choice` in `Export/CMakeLists.txt`; cmake says so in the log of the export) —
they stay for as long as the build folder is there, each build folder (`ios-device-debug`,
`ios-device-release`) with its own. Chosen so they are in no file of the project: the way to
keep an identifier of your own out of a repository others read. A bundle identifier nobody
changed in Xcode follows `Export/CMakeLists.txt`, and choosing the identifier of the file in
Xcode again hands it back to the file. Anything else changed in the Xcode project is gone with
the next export: what is to last belongs in the files of `Export/`.

A game for macOS or iOS runs on the oldest system the libraries of its SDK are built for and on
every newer one: macOS 14 and iOS 15 with an SDK built by the scripts of the engine. The build
takes the number from the SDK. A game that needs a newer system asks for it before the SDK is
looked for in `Export/CMakeLists.txt` — `set(CMAKE_OSX_DEPLOYMENT_TARGET 17.0)`, inside
`if(IOS)` when it is meant for the phones alone; an older one than the libraries have cannot be
asked for.

From a terminal the same build is `Scripts/<Project>/scripts/configure_export.sh <target>` and
`build_export.sh <target>` with `PANDA_SDK_DIR` set; they build with the data the editor cooked
last.

A project in another language than C++ is exported the same way: `Export/CMakeLists.txt` reads
the `"language"` of `.Panda/project.json` and builds the sources of `Scripts/<Project>` into the
game as that language builds them, for the platform of the export — a desktop or iOS. The tool
of the language has to build for that platform: Xcode for a project in Swift, a target of
rustup for one in Rust (`aarch64-apple-ios`, `aarch64-apple-ios-sim`); zig builds for all of
them ([Scripting](scripting.md#the-language-of-a-project)).

## What the game carries

The game starts in the start world and carries **what it can reach from there**:

- the start world and every asset it uses — models, materials, their shaders and textures, the
  environment map, the fonts and sounds its entities and scripts are given;
- the worlds its scripts are given (a `WorldHandle` field of a script, or a list of them: a
  world to go to, or one `WorldAPI::instantiate` places), with everything those use, and so on;
- the engine's own shaders and the registry of the game.

There is no list of scenes to keep: a world is in the game because the game can get to it.

**A game has no instances of worlds.** The cook writes every world with its instances already
expanded — plain entities, as if they had been placed by hand — so nothing is merged when a
world loads, and a world that only stands in other worlds is not in the game as a file of its
own ([Worlds in worlds](instances.md)).

**An asset nothing reaches is left out.** A texture you tried and dropped, a test world, a model
that is not placed anywhere stay in the project and do not grow the game. The cook says so
every time, in the Output panel:

```
Export: 3 asset(s) of the project (10.4 MB) are not reached from the start world and were left
out of the game: Assets/Environment/studio_small_09.hdr, Assets/world.world, …
```

Read it: it is how you notice a file the game was meant to have. The Export window lists the
same after every cook, on its **Left Out** tab: every asset the game does not carry, with its
size; select one to see it in the Content Browser. The list is of the last cook — cook again to
see what an edit changed.

**There is nothing to fill in by hand.** A game cannot use an asset its worlds do not name: a
component holds the asset, or a field of a script does, and a script cannot make a reference from
a number in the code ([Scripting](scripting.md), "Fields"). An asset the warning names and the
game needs is put into a field — for a script that chooses among many, a list field
(`std::vector<Bamboo::WorldHandle> levels`).

Only the files of the `Assets` folder are assets: a picture of a README or a file of the Export
project is not in the game and not in the registry.

## The cooked data

`.Panda/Cooked/Runtime/` is what the Export project puts into the game:

| File | What it is |
| --- | --- |
| `Assets.pak` | every file the game reads, in one file: the worlds, the materials, the textures, the models, the shaders, the files of the module kinds |
| `project.bin` | where the game starts, its name, the shader features of the project |
| `modules.txt` | the modules the game links |

The pack is not compressed: a file in it is read with one seek, the game opens the pack by
reading its table of contents and loads a file when it first needs it. Textures are in the form
the GPU takes (BC7 unless you switched Compressed off), models are arrays of vertices — the game
parses no glTF, PNG, JSON or HLSL.

`.Panda/Cooked/report.json` is the account of the last cook: the start world, the size of the
pack, what each kind of asset takes, every file of the pack from the largest with what it holds
(`2048×2048 BC7, 11 mips` of a texture, the vertices and indices of a model, the entities of a
world), the assets left out and the warnings. Look there when the game is larger than you
expected.

The whole `.Panda/Cooked` folder is made again by every cook; do not put it into version
control.

## Saves

`Bamboo::ApplicationAPI::getPersistentDataPath()` is the folder of the game for what it keeps
between runs — `~/Library/Application Support/<Game>/SaveData` on macOS, `%APPDATA%\<Game>\SaveData`
on Windows, `Documents/SaveData` of the app on iOS; in the editor it is `.Panda/SaveData` of the
project. The folder is made when the game asks for it: a game that keeps nothing leaves nothing
on the player's disk.

## Checking a build without looking at it

A built game can play a number of frames and leave by itself — for a script, for CI, for a
coding agent. Set the environment of the process:

| Variable | Meaning |
| --- | --- |
| `PANDA_CHECK_FRAMES=<n>` | play n frames, then exit: code 0 — it ran, 2 — its data did not load, 3 — it did not leave in time |
| `PANDA_CHECK_SHOT=<file>` | write the picture of the last frame to the file (raw RGBA with a small header) |
| `PANDA_CHECK_TIMEOUT=<seconds>` | how long the run may take before it is ended with code 3 (60 by default) |

```sh
PANDA_CHECK_FRAMES=120 Export/build/macos-debug/Debug/MyGame.app/Contents/MacOS/MyGame; echo $?
```

The run does not disturb you: its window leaves the keyboard to the application you work in, and
the game begins with an empty save folder of its own, gone when the run ends — your own saves are
neither read nor written.

Without `PANDA_CHECK_FRAMES` the game is the game. A game that cannot load its data — the pack
is missing or was made by another version of the engine — does not stay as an empty window: it
says so in a message of the system (macOS and Windows) and in its log, and exits with code 2.
In a check run it shows no message: nobody is there to close it.

An agent does the whole check through the editor ([Working with Zed and coding
agents](zed-and-agents.md)): the `export` tool cooks and answers with the account of the cook,
`build` with `target: "export"` builds the game, and `export` with `action: "run"` plays it and
answers with its log, how it ended and the picture of its last frame.
