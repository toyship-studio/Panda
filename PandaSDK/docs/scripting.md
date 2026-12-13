# Scripting

Scripts are C++ classes in `Scripts/<ProjectName>/src/`; they are built into a dynamic library
and loaded by the editor/runtime. The entry points and the API are PandaSDK (the `Bamboo/*`
headers).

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
  minimized; on a mobile platform it went to the background) and `false` when it resumes.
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
  components of its entities: a day that turns to night turns its sun — a sky that names no
  environment map follows it by itself — or changes its sky
  (`SkyComponentAPI::setEnvironmentMap`, `setAmbientColor`, … of the entity of the sky);
  `SkyComponentAPI::setMain`, `CameraComponentAPI::setMain`, `DirectionalLightComponentAPI::setMain`
  make another one the main one of the world (a sky of the night, the camera of a cutscene).
- `WorldAPI::destroyEntity` may be called from any callback, for any entity, the script's own
  included: the entity is destroyed after the callbacks that are running now, and until then it
  is still in the world.
- `WorldAPI::instantiate(original)` makes a copy of what an `EntityHandle` names, with everything
  under it: a new instance of a **prefab** (a field of the type `EntityHandle` takes a prefab in
  the inspector), or a duplicate of an entity of the world. With a parent and a place —
  `instantiate(original, parent)`, `instantiate(original, position, rotation)`,
  `instantiate(original, parent, position, rotation)` — the copy stands there before its
  scripts start. The copy is whole when the call returns: its bodies are in the simulation, its
  scripts are created with the values of their fields and have had their `start`, and what its
  entities name of each other (a script field, a joint) are the entities of the copy. An
  invalid handle comes back when the original is neither a prefab nor an entity. See
  [Prefabs](prefabs.md).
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

- an `EntityHandle` is the id of an entity and may be made from one: entities are not cooked. A
  prefab is an asset, and a handle that names one comes from a field like any asset: the cook
  packs the prefabs the fields of the game name, and a prefab named by a number in the code is
  not in the game.

A handle a call returns — `SpriteRendererComponentAPI::getTexture`, a mesh or a texture the
script created with `AssetManagerAPI` — is used like the handle of a field.

The world is the only source of a published field: when Play starts the engine writes every field
of the script from the world, and a field the world does not list is written as zero. The
initializer in the class (`float speed = 2.f`) is therefore not a default — it only documents a
sensible value.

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
