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
- **Prefabs**: a tree of entities in a file of its own, placed in worlds and in other prefabs;
  an instance is a reference and what differs, found when the file is written; a prefab opens
  in a tab like a world; Revert, Apply and Apply Forced; a script makes copies of a prefab an
  entity field holds; a game is cooked with its instances expanded (`context/prefabs.md`).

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
   volumetric light (`context/atmosphere.md`). The sky of the air — the sun, the sky and its
   light from one model, following the sun — and the fog lit by it are done
   (`context/lighting.md`).
3. **Richer scenes and editor UI polish**: models through `scripts/fbx_to_gltf.sh`, vegetation
   assets.
4. **Sound** (in progress, `context/audio.md`): the Audio module on miniaudio — clips as assets,
   the mixer, the source and listener components with their world system, the script API and the
   editor side are done; ahead are music across world switches, import settings per clip, a clip
   field type for scripts, the iOS audio session.
5. **Demo games**: bring workflows to production quality regularly (quality, not quantity).
6. **Loading a world into a running one** (additive): the engine side exists, the script API and
   the rules for the ids of the loaded entities do not (`context/architecture.md`, "Open items").
7. **Prefabs, next steps** (`context/prefabs.md`, "Open items").
8. **Input actions**: a mapping layer over raw input (mobile, gamepad, remapping).
9. **Cooking, next steps** (`context/export.md`, "Open items"): the shaders of one backend per
   export target, a cook that reuses unchanged entries. Deferred: a cached snapshot of the asset
   registry in `.Panda/` (path → id, mtime), needed only at tens of thousands of assets; a cache
   is never the truth and never goes into git.
10. **Skeletal animation**: import, runtime pose, clips, skinning, preview.
11. **UI and text**: clipboard and IME basics, accessibility for people (the elements of a
    window exist for UI tests; a bridge to the screen reader of a system does not), richer
    controls. A view hierarchy debugger for game UI in the editor (Play → Pause → snapshot of all UI windows →
    tree, properties and a frozen preview) is planned but not started.
12. **Editor scene UX, next steps**: better hierarchy, prefab workflow, scene operations.
    The command palette exists (⇧⌘P: the commands of the editor and the items of the menus);
    theme selection and "go to an asset or an entity" are its next lists. Copy
    and paste of components in the inspector — also the way to carry values tuned in Play over
    to the world being edited (Play edits are discarded on Stop, and Save in Play does not save
    them). Undecided: auto save on a timeout (the doubt is terrain, whose `.terrain` file is
    rewritten as a whole); if done, a timeout in Settings plus a debounce.
13. **Editor structure**: `EditorLayer` is wide rather than long (it implements several output
    protocols at once); the viewports moved out into `EditorViewports`, the rest of the split by
    axis of change is analyzed but not done.
14. **Vulkan**: not implemented; on Apple use MoltenVK to check performance; do not block
    export or mobile on it (the GLES path exists).
15. **Android**: do not name mobile logic iOS-specific; the GLES path suits Android too.
16. **Swift scripting**: possible with a flat C ABI; not a priority, do not complicate ahead.
17. **Dev tools** (independent of each other): debug drawing (the engine has none: command
    buffers rendered under a dev flag, wanted in the script ABI), compound undo
    (`BeginCompound` / `EndCompound` in `CommandHistory`: multi-selection and "add component plus
    defaults" in one Cmd+Z), a dev build of the game separate from `PND_EDITOR`.
18. **Editor localization**: `tr()` across the editor plus string plugins, once the UI settles.
19. **Vegetation as a module**: the flora impostors and the vegetation material templates out of
    the core into `dev.pandaengine.vegetation`, which Terrain and the authoring tools depend on
    (`context/plugins.md`, open items).
