# PandaSDK overview

The SDK for game scripts: the headers are in `include/Bamboo/`, and it is linked into the
project's script library (the template `Scripts/<ProjectName>/CMakeLists.txt` is already set up).
Scripts talk to the engine through a stable ABI — the editor and SDK versions must match in ABI.

## Headers by task

- `Script.hpp` — the script base class and lifecycle; `ScriptRegistry/` + `REGISTER_SCRIPT` —
  registration; `PANDA_FIELDS_*` — publishing fields.
- `Bamboo.hpp` — the core: basic types, `hashString` (FNV-1a — `fieldId` values are computed with
  it).
- `EntityAPI.hpp` — an entity: its name, adding components, access to its scripts
  (`getScript<T>`).
- `WorldAPI.hpp` — the world: loading worlds (level transitions), finding entities by tag,
  creating/destroying entities.
- `Input.hpp`, `Key.hpp` — keyboard/mouse/touch.
- `Components/` — access to engine components from scripts (transform, camera, the sky — its
  environment map, ambient light and exposure for another time of day —, directional
  light, point light, mesh, sprite renderer; rigid bodies, the mesh collider — its mesh at runtime — and the
  joints — the wheel's motor, steering and suspension, the prismatic and distance motors and
  targets, the motor joint's velocities — come with the Physics module).
- `Assets/` — working with the assets a script was given (the fields of a material, the pixels
  of a texture, the bytes of a font, the geometry of a model — `MeshAPI::read`) and with the
  meshes and textures it creates at run time.
- `Physics3DAPI.hpp` — queries against the 3D physics world: ray cast (entity, point, normal,
  distance and friction of the hit surface); `Joint3DAPI.hpp` — the reaction of a joint, for
  connections that break; provided by the Physics module.
- `CharacterMoverAPI.hpp` — character movement on top of physics; provided by the Physics
  module. Without the module the physics calls do nothing and return zeros.
- `TerrainAPI.hpp` — terrain queries (height etc.); provided by the Terrain module.
- `AudioAPI.hpp`, `Components/AudioSourceComponentAPI.hpp` — the buses of the mixer and the
  audio source of an entity (play, stop, pause, one-shots, volume, pitch, where it plays and how
  long its clip is); provided by the Audio module. A script reaches a sound through the entity
  that carries the Audio Source (an `EntityHandle` field); the clip and the spatial settings are
  set in the inspector. Music that goes from one piece into the next is two sources: the script
  starts the next one when `getLength − getTime` of the playing one is the length of the
  change, and moves the two volumes every frame.
- `Components/ParticleEmitterComponentAPI.hpp` — the particle emitter of an entity: switching
  its emission, and particles at once (`emit`, `emitAt`: a puff, a splash, the chips of what
  broke — at a place of the world, tinted, each showing a part of the texture of the emitter's
  material); provided by the Particles module. The rate, the sizes, the colors and the material
  are set in the inspector.
- `UI/` — PandaUI from scripts; `UI/FontAPI.hpp` — a font of the project (a `FontHandle`
  field) in that UI; the look of a game — `docs/ui.md`.
- `Async.hpp` — background jobs (the work/complete model).
- `Net.hpp` — networking: HTTP requests, TCP connections and servers, UDP datagrams
  (`docs/net.md`).
- `Math.hpp`, `Logger.hpp` (`LOG_INFO/...`), `Allocator.hpp`, `Base.hpp`.
- `ApplicationAPI.hpp` — the application (time, quit, etc.).

## The other languages

A project is written in C++ unless its `"language"` says otherwise (`docs/scripting.md`, "The
language of a project"). What a package holds for the other languages is there only in an SDK
that was packaged with them:

- `languages/<id>/` — a folder a language: `language.json` (what the editor shows of it and
  looks for), `language.cmake` (how its scripts are built) and `template/` (what a new project
  in the language is given besides the files of every project). The editor offers the
  languages it finds here.
- `include/CBamboo/`, `include/CPandaUI/` and the libraries of these names — the game API and
  the interface in the form of C: every language but C++ calls the engine through them. A
  project in C includes `<PandaScript.h>` (`languages/c/include/`), which brings both.
- `bindings/swift/` — the modules `Bamboo` and `PandaUI` of Swift; `bindings/rust/` — the
  crates `bamboo` and `pandaui` of Rust. Both come as sources, compiled by the build of a
  project. A language that reads the headers of C itself has nothing here: the module `panda`
  of Zig is a file of `languages/zig/`.
- `bindings/Bamboo.api.json`, `bindings/PandaUI.api.json` — the description of the API all of
  them are written from: what another language starts from.

## Related documentation

- `docs/world-format.md` — the `.world` format (edited as text).
- `docs/assets.md` — the asset registry, `.mat`, import.
- `docs/scripting.md` — scripts, fields, the manifest, building; `docs/scripting-c.md`,
  `docs/scripting-swift.md`, `docs/scripting-rust.md`, `docs/scripting-zig.md` — the same in the
  other languages of a project.
- `docs/net.md` — networking from scripts: HTTP, TCP, UDP.
- `docs/ui.md` — the UI of a game: a screen, a view of one's own, and the look — fonts,
  appearances, images and the layer of a view.
- `docs/modules/` — writing an engine module: the layout and the build, the registries page by
  page, the editor and SDK parts, data compatibility, the tests, a checklist, the samples.

The full API signatures are in the headers themselves; they are compact and commented.
