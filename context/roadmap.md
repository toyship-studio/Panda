# Roadmap

Large directions that are still ahead. Finished work is one line with a pointer to its contract.

## Done

- **PBR and materials**: built-in Unlit / Lit / PBR, creation from the Content Browser, dirty
  state and Cmd+S.
- **Asset previews**: a material and a model in a little viewport of the asset tab (a stage — a
  small world — seen through an orbit camera), asynchronous thumbnails of materials, models and
  textures (`context/architecture.md`, "Asset previews").
- **Post-processing and HDR**: a `.postfx` chain on the camera, linear RGBA16F, implicit tonemap,
  built-in bloom.
- **Joints 2D/3D**: Revolute, Distance, Spherical and Wheel components with test scenes; the
  wheel joint is driven from scripts (`context/physics.md`). Not started: a ragdoll scene, a motor
  API for the revolute joint, helper drawing.
- **3D physics**: box3d, colliders, character mover, events, ray cast and body dynamics for
  scripts (`context/physics.md`).
- **Vehicles**: a car on wheel joints, a car on rays and an obstacle track in PhysicsTest; the
  fixed physics step with `fixedUpdate` and interpolated poses (`context/physics.md`).
- **Metal backend**: the default on desktop Apple platforms; D3D11 and OpenGL/GLES exist.
- **Terrain**, including flora (`context/terrain.md`).
- **Shadows**: CSM and the Occlusion Volume (`context/lighting.md`).
- **glTF material import**: materials are created on import (PBR default, shared `<name>.mat`,
  empty slots merged); textures need no manual import.
- **Export Game / Runtime**: export without engine sources (PandaSDK), cooked `.Panda`,
  PandaRuntime; on macOS the SDK ships inside `PandaEditor.app`.
- **Shader toolchain**: slangc plus vendored SPIRV-Cross, no Vulkan SDK
  (`context/rendering.md`).
- **Smoke tests**: `Miren/Smoke` and `Panda/Smoke` (`scripts/*_run_smoke.*`), Metal and GL.
- **Editor scene UX core**: editor tabs, asset well, asset picker, the document model, rollback
  of Play mutations.
- **Safer script handles**: `resolveScriptEntity` guards across the whole ABI.
- **Modules and plugins**: engine and editor registries, terrain and particles as modules, theme
  plugins (`context/plugins.md`).
- **World view and Game in the world tab**: the editor's view and the game's frame as two viewports over one
  world render per frame; Simulate is gone (`context/architecture.md`, "The World view and the Game").
- **Commands and the keymap**: one registry of the commands of the editor, the keys in one table
  with a user `keymap.json`, the command palette, the Keymap page
  (`context/architecture.md`, "Commands").
- **The Settings window**: the editor settings, the project settings and the keymap in a second
  native window over the editor (`context/architecture.md`, "The Settings window").
- **Fog**: a height fog lit by the world, one pass before the postprocessing
  (`context/lighting.md`, "Fog").
- **Compressed textures**: BC7 at cook time with the mips in the file, decoded where the device
  has no block formats (`context/rendering.md`, "Compressed textures").
- **Cooking and packaging**: the game is cooked from the files of the project — its start world
  and what that reaches — into one pack the runtime reads through `GameFiles`; a model is cooked
  to arrays, an asset nothing reaches is left out and named; a built game is checked by a run
  that plays some frames and leaves (`context/export.md`).
- **Several worlds in a game**: the game starts in the start world of the project settings and
  carries the worlds its scripts are given; there is no scene list (`context/export.md`).
- **A game is what its files name**: a script gets an asset from a field and cannot make a
  reference from a number, a field may be a list (`std::vector` of a field type), and the cook
  needs no list of assets kept by hand (`context/export.md`, `context/architecture.md`, "SDK
  API").
- **The editor can be tested through its UI**: a view says what it is, shows and holds, the
  window is a tree of such elements, a control is named by a path instead of a point, and an
  editor nobody sits at (`--unattended`) is driven through its MCP server by a test that lives
  outside this repository (`context/pandaui.md`, "Elements: what a UI test sees";
  `context/architecture.md`, "Editor: the MCP server").
- **Worlds placed in worlds** (December 2026: the prefab format went): one kind of file, the
  world, with one root; any world is placed in another, an instance is a reference and what
  differs, found when the file is written; Revert, Apply and Apply Forced; the World view puts
  a world without a sky on a stage; a script places a world in the running one (additive
  loading, with the ids of an instance); a game is cooked with its instances expanded
  (`context/instances.md`).
- **Entities drawn together** (December 2026): the entities of one mesh and one material are one
  instanced draw in each pass, picking included (`context/rendering.md`).
- **The particle emitter on the GPU** (December 2026): a particle is a function of time computed
  by the vertex shader from records of births; the emitters of one kind are one draw, without a
  stream of instances; a quad takes any particle material — a particle shader of a project, or a
  lit template that casts shadows (`context/particles.md`, §1–2).
- **What copies of a world have** (December 2026): a field of the type of a component says it;
  the trees of a terrain layer carry the colliders and the emitters of their world, placed by
  cells and following edits of the trees and of the relief; the editor names what a tree world
  holds that its trees do not (`context/instances.md`, `context/particles.md`, §4).
- **The parent of a material and the effects of a project** (December 2026): a material takes
  from its parent what it does not set; the falling leaves left the engine for a particle effect
  a project builds — an emitter in the world of a tree, its material a child of the crown
  material (`context/rendering.md`, "Parents of materials"; `context/particles.md`, §3).

## Ahead (order is open to discussion)

0. **Static meshes in the Occlusion Volume**: on demand; see "Open items" in
   `context/lighting.md`. Rejected there: clouds and a sun mask, far shadows beyond the CSM
   distance, CSM changes.
1. **Public release and infrastructure**: CI, signed builds, auto-update, the documentation site,
   the portal and the plugin registry (`context/infrastructure.md`). The engine-side preparation
   (frame phases, core systems and physics through the registries, the settings scopes, the
   document model, the module author guide) is done. Later a Bamboo API reference generated from
   the SDK headers, on the documentation site and as help inside the editor.
2. **The look of a landscape**: foliage as a lit mass to the horizon, the air over a distance,
   volumetric light (`context/atmosphere.md`). The sky as a material, with the air — the sun,
   the sky and its light from one model, following the sun — as the sky of the example
   landscape, and the fog lit by any sky are done (`context/lighting.md`, "The sky").
3. **Richer scenes and editor UI polish**: models through `scripts/fbx_to_gltf.sh`, vegetation
   assets.
4. **Sound** (in progress, `context/audio.md`): the Audio module on miniaudio — clips as assets,
   the mixer, the source and listener components with their world system, the script API and the
   editor side are done; ahead are music across world switches, import settings per clip, a clip
   field type for scripts, the iOS audio session.
5. **Demo games**: bring workflows to production quality regularly (quality, not quantity).
6. **Worlds placed in worlds, next steps**: the open items of `context/instances.md`.
7. **Input actions**: a mapping layer over raw input (mobile, gamepad, remapping).
8. **Cooking, next steps** (`context/export.md`, "Open items"): the shaders of one backend per
   export target, a cook that reuses unchanged entries. Deferred: a cached snapshot of the asset
   registry in `.Panda/` (path → id, mtime), needed only at tens of thousands of assets; a cache
   is never the truth and never goes into git.
9. **Skeletal animation**: import, runtime pose, clips, skinning, preview.
10. **UI and text**: clipboard and IME basics, accessibility for people (the elements of a
    window exist for UI tests; a bridge to the screen reader of a system does not), richer
    controls. A view hierarchy debugger for game UI in the editor (Play → Pause → snapshot of all UI windows →
    tree, properties and a frozen preview) is planned but not started.
11. **Editor scene UX, next steps**: better hierarchy, the workflow of placed worlds, scene
    operations.
    The command palette exists (⇧⌘P: the commands of the editor and the items of the menus);
    theme selection and "go to an asset or an entity" are its next lists. Copy
    and paste of components in the inspector — also the way to carry values tuned in Play over
    to the world being edited (Play edits are discarded on Stop, and Save in Play does not save
    them). Undecided: auto save on a timeout (the doubt is terrain, whose `.terrain` file is
    rewritten as a whole); if done, a timeout in Settings plus a debounce.
12. **Editor structure**: `EditorLayer` is wide rather than long (it implements several output
    protocols at once); the viewports moved out into `EditorViewports`, the rest of the split by
    axis of change is analyzed but not done.
13. **Vulkan**: not implemented; on Apple use MoltenVK to check performance; do not block
    export or mobile on it (the GLES path exists).
14. **Android**: do not name mobile logic iOS-specific; the GLES path suits Android too.
15. **Other languages** (`context/bindings.md`): a project is written in C++, C, Swift, Rust or
    Zig — scripts, fields, the whole game API and the interface, a view of one's own, Play and
    an exported game; run on macOS, on Linux and on the iOS simulator — when the SDK is
    packaged for the language. Ahead, each a decision first: Windows, which was never run; the
    other classes a project derives from (a layout of a collection, typed text); Zig with the
    names of the language in place of the C form; a language as a package a released SDK is
    given; whether a release is packaged with the languages; and what `vision.md` says of the
    language of game logic.
16. **Dev tools** (independent of each other): debug drawing (the engine has none: command
    buffers rendered under a dev flag, wanted in the script ABI), compound undo
    (`BeginCompound` / `EndCompound` in `CommandHistory`: multi-selection and "add component plus
    defaults" in one Cmd+Z), a dev build of the game separate from `PND_EDITOR`.
17. **Editor localization**: `tr()` across the editor plus string plugins, once the UI settles.
18. **Vegetation as a module**: the flora impostors and the vegetation material templates out of
    the core into `dev.pandaengine.vegetation`, which Terrain and the authoring tools depend on
    (`context/plugins.md`, open items).
