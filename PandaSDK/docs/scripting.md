# Scripting

Scripts are the code of a game: classes in `Scripts/<ProjectName>/src/`, built into a dynamic
library the editor loads and linked into an exported game. The API is PandaSDK (the `Bamboo/*`
headers). This page writes them in C++, the language of a project unless the project says
otherwise; a project in another language has the same scripts in other words
([The language of a project](#the-language-of-a-project)).

## Script skeleton

```cpp
#include <Bamboo/Script.hpp>
#include <Bamboo/Bamboo.hpp>

using namespace Bamboo;

class MoveScript : public Script {
public:
    float speed = 2.f;
    int lives = 3;

    PANDA_FIELDS_BEGIN(MoveScript)
    PANDA_FIELD(speed)
    PANDA_FIELD(lives)
    PANDA_FIELDS_END

    void start() override;
    void update(float deltaTime) override;
};

REGISTER_SCRIPT(MoveScript)
```

- `REGISTER_SCRIPT(Class)` makes the class visible to the engine (the class name = `name` in the
  world's `scriptListComponent`).
- Lifecycle (all methods are optional): `start`, `fixedUpdate(step)`, `update(dt)`,
  `lateUpdate(dt)`, `beginCollisionTouch(other)` / `endCollisionTouch(other)`,
  `beginSensorOverlap(sensor)` / `endSensorOverlap(sensor)`, `onApplicationFocus(focused)`,
  `onApplicationPause(paused)`, `shutdown`.
- Focus and pause. `onApplicationFocus(false)` — the game lost the input: in the editor the Game
  tab lost the keyboard focus (a click on another panel), in a game the window did. Until the
  focus comes back `Input` reports nothing pressed, no mouse deltas and no touches, and a locked
  cursor is released; a game that wants the cursor locked locks it again in
  `onApplicationFocus(true)`. While the cursor is locked (`ApplicationAPI::setCursorLocked`) the
  mouse is the game's alone — its moves, buttons and wheel go to `Input` and never to the UI of
  the game (a locked cursor points at nothing); a game frees the cursor to let its menu be
  clicked. Fingers reach the UI either way. `onApplicationPause(true)` — the game is suspended (the window was
  minimized; on a phone it went to the background) and `false` when it resumes.
- Saving. A phone ends a game it holds in the background without another word: `shutdown` is not
  called. Save what must not be lost as it changes, or in `onApplicationPause(true)` at the latest.
- Physics runs with a fixed step (60 per second). `fixedUpdate` is called before every step, with
  the step length — zero, one or several times a frame: forces, impulses, motor targets, the
  character mover and everything that drives bodies belong there, and the transforms of bodies
  hold their exact poses. `update` and `lateUpdate` run once a frame with the frame time:
  cameras and everything that is drawn. A body's transform in `update` is its pose interpolated
  for the frame, a step behind the simulation, so that it moves smoothly at any frame rate.
- Time. `deltaTime` of `update` is the game time of the frame: the real time, but no more than
  four physics steps (1/15 s). On a slower frame the whole game slows down together — physics
  and timers alike. `ApplicationAPI::getTime()` is the real time of the application, not a game
  clock.
- Input. `isKeyPressed` is the state of a key. `isKeyJustPressed` reports a press once: in
  `update` during the frame of the press, in `fixedUpdate` by exactly one step — so a one-shot
  action can be read where it is used. In the editor the input belongs to the game only while
  the world tab shows the Game and the Game has the keyboard focus (a click on the game gives
  it; the mouse over the Game counts for pointer input): typing into the inspector or clicking
  the Hierarchy during Play does not reach the scripts. The keys of the window are released when
  it loses the focus.
- Haptics. `Haptics::play(Haptic::Light)` (`Bamboo/Haptics.hpp`) — a short tap felt in the hand,
  the answer of a phone to what a finger did; `Light`, `Medium`, `Heavy` say how firm. iOS plays
  it on its motor and keeps to the switch of the system haptics; the editor and the desktops have
  no motor in the hand, and the call does nothing there — a game calls it wherever it runs.
- The world. A game runs one world at a time, and a script never names it: `WorldAPI` acts in
  the world the script runs in, an `EntityHandle` is an entity of that world. `WorldAPI::load`
  replaces the world with another world file at the end of the frame. How the world looks is
  components of its entities: a day that turns to night turns its sun — a sky shader that
  follows the sun redraws the sky and its light by itself — and may set the fields of the sky
  material (`MaterialAPI::setFloat`, … of the material; `MaterialAPI::getFloat` reads one as the
  material draws it) or the ambient of the sky (`SkyComponentAPI::setAmbientColor`, …);
  `SkyComponentAPI::setMain`, `CameraComponentAPI::setMain`, `DirectionalLightComponentAPI::setMain`
  make another one the main one of the world (a sky of the night, the camera of a cutscene).
- `WorldAPI::destroyEntity` may be called from any callback, for any entity, the script's own
  included: the entity is destroyed after the callbacks that are running now, and until then it
  is still in the world.
- `WorldAPI::instantiate(world)` places a world — a `WorldHandle` of a field — in the running
  one: a new instance of it, with everything under its root. `WorldAPI::instantiate(entity)`
  duplicates an entity of the running world, with everything under it. With a parent and a
  place — `instantiate(…, parent)`, `instantiate(…, position, rotation)`,
  `instantiate(…, parent, position, rotation)` — the copy stands there before its scripts
  start. The copy is whole when the call returns: its bodies are in the simulation, its
  scripts are created with the values of their fields and have had their `start`, and what its
  entities name of each other (a script field, a joint) are the entities of the copy. An
  invalid handle comes back when the world or the entity is not there. See
  [Worlds in worlds](instances.md).
- A transform set from a script is a teleport: the body stops and nothing draws the way from the
  old place. The bodies of the entities under it are teleported with it: a car whose wheels are
  children of the chassis is moved by moving the chassis. `CharacterMoverAPI::move` from
  `fixedUpdate` is a continuous motion, drawn smoothly between the steps.
- `TransformComponentAPI` works in the space of the parent. A body may be a child of any entity:
  the simulation moves every body on its own, whatever stands above it, and keeps the transform
  of a child relative to its parent.

## Fields

`PANDA_FIELD(name)` publishes a class member: it appears in the editor's inspector and gets its
value from the world (`scriptFields`). A field is one value — `int`, `float`, a reference to an
entity, a texture, a material, a world, a font or a mesh (`EntityHandle`, `TextureHandle`,
`MaterialHandle`, `WorldHandle`, `FontHandle`, `MeshHandle` — a model of the project, a
`.gltf`), an asset of a kind a module brings (`AudioClipHandle` of the Audio module: a sound
file) — or a list of them, a `std::vector` of one of those types:

```cpp
std::vector<Bamboo::WorldHandle> levels;      // the levels of the game, in order
std::vector<Bamboo::TextureHandle> frames;
std::vector<Bamboo::EntityHandle> waypoints;
std::vector<float> delays;

PANDA_FIELDS_BEGIN(Menu)
PANDA_FIELD(levels)
PANDA_FIELD(frames)
PANDA_FIELD(waypoints)
PANDA_FIELD(delays)
PANDA_FIELDS_END
```

A list is a block of rows in the inspector. **+** adds an empty item, the bin removes one, and
an item is moved by dragging its index onto another row (the arrow moves it up by one). Values
come by a drop on the **header** of the list: an asset from the Content Browser, an entity from
the Hierarchy — and a **folder** from the Content Browser, which adds every asset of the kind of
the list that lies in it and under it, in the order of their names. A drop on the value of an
item replaces that value, as on any field. An edit of the list itself — a drop of a whole folder
included — is one step of Undo. Several assets selected in the Content Browser go to a list at
once the same way; selecting assets shows their own form, so keep the tab of the entity open
first (a double click on the tab).

**A script gets an asset from a field and from nowhere else.** A handle of an asset has no
constructor from a number: `WorldHandle(3100002001)` does not compile. This is what lets an
exported game carry exactly what it uses — the cook reads the fields of the scripts of a world
and takes the assets and the worlds they hold ([Exporting a game](export.md)); an id written in
the code would name nothing it can see. So:

- a script that chooses among several assets — levels, skins, frames, variants — publishes a list
  and takes an item of it;
- `handle.id()` is the id of the asset: for a log, for comparing, and for a save file or a
  network message. A saved id becomes a handle again by looking for it among the handles the
  script was given:

  ```cpp
  Bamboo::WorldHandle levelById(uint32_t id) const {
      for (Bamboo::WorldHandle level : levels) {
          if (level.id() == id) { return level; }
      }
      return {};
  }
  ```

- an `EntityHandle` is the id of an entity and may be made from one: entities are not cooked.

A handle a call returns — `SpriteRendererComponentAPI::getTexture`, a mesh or a texture the
script created with `AssetManagerAPI` — is used like the handle of a field.

The world is the only source of a published field: when Play starts the engine writes every field
of the script from the world, and a field the world does not list is written as zero. The
initializer in the class (`float speed = 2.f`) is therefore not a default — it only documents a
sensible value.

A value belongs to the name of its field. A field that was renamed, removed or given another type
loses its value with the build that brings the change. Until that build nothing is lost: a world
that came together with new scripts can be opened, edited and saved before they are built, and
the inspector names the values that wait for the build.

An edit in the inspector during Play is written into the running script at once, so a value read
in `update` can be tuned while the game runs; a value used only in `start` has to be applied
again by the script. Play runs on a copy of the world: Stop brings the values back, and Save
(Cmd+S in the World view) during Play saves the world being edited, not the copy. A value found in Play is typed in
again after Stop.

## Fonts in the UI

A font of the project (`.ttf`, `.otf` or `.ttc` under `Assets/`) reaches a script through a
`FontHandle` field, chosen in the inspector like a texture. `Bamboo::UI::font(handle, size)`
(`Bamboo/UI/FontAPI.hpp`) gives a `PandaUI::Font` for any label or button of the script's
windows; `Bamboo::UI::registerFont(handle)` returns the family itself for a `PandaUI::Font` built
by hand. The face is rasterized once per script load and shared by every window, the ones that
exist and the ones opened later; a character the font lacks is drawn with the built-in UI font;
one file is one weight (Medium and Bold of the family resolve to the same face). An unset or wrong
handle gives the built-in Sans. `Bamboo::FontAPI::readData(handle)` (`Bamboo/Assets/FontAPI.hpp`)
hands out the bytes of the file for anything else.

## Manifest for tools: `.Panda/scripts-manifest.json`

On every (re)load of the script bundle the editor writes out a manifest:

```json
{ "scripts": [ { "name": "MoveScript", "scriptFields": [
    { "fieldId": 123456789, "name": "speed", "type": "float" } ] } ] }
```

This is where an agent takes the exact `name`/`fieldId`/`type` for binding values in `.world`
(see world-format.md) — there is no need to compute `fieldId` by hand. A list field has
`"list": true` next to the type of one of its values. The file does not exist until the scripts
have been loaded in the editor at least once.

## The language of a project

A project is written in one language. It is chosen when the project is made (New Project,
**Language**) and written in `.Panda/project.json` as `"language"`; a project without the line
is in C++. The scripts, the screens of the game and everything else the project compiles are in
that language: a project is not written in two.

| `"language"` | A script is | Its fields | Page |
| --- | --- | --- | --- |
| `cpp` | a class that derives from `Bamboo::Script`, named by `REGISTER_SCRIPT` | `PANDA_FIELD` | this one |
| `c` | a structure described with `PANDA_SCRIPT` | `PANDA_FIELD(member, KIND)` | [C](scripting-c.md) |
| `swift` | a class that derives from `Script` | `@Field var` | [Swift](scripting-swift.md) |
| `rust` | a structure that implements `Script` | `script!(Type { members })` | [Rust](scripting-rust.md) |
| `zig` | a structure that `scripts` of `src/root.zig` lists | `pub const fields` | [Zig](scripting-zig.md) |

What this page says of a script holds in every language: when each method is called, what a
field may hold, that the world is the only source of its value, what the inspector does with
it, the manifest and the build. The names are those of the C++ API in the case of the language
— `Bamboo::WorldAPI::findByTag` is `WorldAPI.findByTag` in Swift, `WorldAPI::find_by_tag` in
Rust, `bamboo_world_api_find_by_tag` in C and, as it reads the headers of C, in Zig — and the
interface of a game is PandaUI in each of them ([The UI of a game](ui.md)).

The editor offers the languages its PandaSDK is packaged with (the folders of `languages/` in
the package; `PANDA_SDK_LANGUAGES` when the SDK is built from the sources of the engine), and
the form says when the tool of a language is not on the machine: the Swift compiler, cargo,
zig.
C++ is always there, and a project in C++ meets nothing of the others.

The languages besides C++ call the engine through its C form, written by the build of the SDK
from a description of the C++ API. All of the API is there — the game API, the API of the
modules and the interface: the build of the SDK stops at a function that has no form in C and
no reason to be left out. What stays in C++ alone is what has no meaning outside it:

- `EntityAPI::getScript` — the script of another entity by its C++ class. A script of another
  entity is reached by what the language has: an object the scripts share, a list they keep;
- the forms of `Async::run` that take the type of a result from a lambda, and `Logger::log` with
  a C format: a language carries the result of a job in what its two functions share, and
  formats a line of the log itself.

A view of one's own — it draws by itself, takes the pointer and the keys itself, says its own
size — and a button, a slider or any other widget with a behaviour of its own are written in
every language (the page of the language, "A view of one's own"). Of the classes of the
interface a project derives from, two are left to C++: the layout of a collection
(`CollectionViewLayout`) and a view that takes typed text (`TextInput`).

A project in any of the languages is built for every platform a game of the engine is built
for — macOS, Windows, Linux, iOS — by the tool of the language for that platform: Swift 6.2 or
newer (Xcode 26 on a Mac, a toolchain of [swift.org](https://www.swift.org/install/) on Linux and
Windows), cargo with the standard library of the platform (`rustup target add <target>`, the
message of the build names it), zig 0.17, which builds for any of them from any machine. The
pages of the languages say what each needs. The builds for Windows are written by the rules of
each toolchain and have not been run on a Windows machine yet.

## Build and reload

- From the editor: Build Scripts (Cmd/Ctrl+B), or the CMake panel (Configure, Build, Clean).
  After a successful build the fresh library is picked up automatically — when the game stops,
  if it plays. The cmake, the generator and the compilers are the Toolchain section of the
  editor settings (`"toolchain"` in the editor's `settings.json`: `cmake`, `generator`,
  `cCompiler`, `cxxCompiler` — a command or a path each, empty for the default).
- From a terminal: `Scripts/<ProjectName>/scripts/configure_scripts.sh debug` and
  `build_scripts.sh debug` (the SDK paths come from the environment, see the scripts). The
  editor picks up the fresh library by itself (when it is in front and the game does not play),
  along with changed assets and the world. Running the game and debugging are always left to a human.
