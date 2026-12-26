# Panda project context

The working context for continuing development without chat history: the current contracts of
the subsystems and the plans that are still open. A finished plan is removed; its result is
described by the code and by a compact contract here. History lives in git.

Read the document of a subsystem before changing it, and update it in the same change when a
contract moves.

## Vision

- `vision.md`: what Panda is — a lightweight "tiny Unity", configured by text, fast because a
  project enables only what its game needs, scripted in native code. Read it before any decision that
  changes what the engine offers or how it is configured.

## Contracts

- `architecture.md`: library boundaries, the project model, the MVC contract of editor panels;
  World (frame, systems, registry copies, change flag and command history); scripting (Bamboo,
  PandaSDK, ABI, binding, lifecycle); multithreading (PandaAsync: work / complete, thread safety).
- `pandaui.md`: PandaUI architecture, UIKit as the reference of its API (what plays what, what
  differs and why), overlays (popup, modal, dialog), integration with the runtime and the SDK.
- `rendering.md`: the Miren input model and 3D textures, the shader toolchain (slangc, shader
  includes, global UBOs generated from C++ structs), system material fields and scene wind.
- `lighting.md`: sun shadows (CSM), lamps, ambient occlusion, the Occlusion Volume, the fog, the
  sky as a material and the light it gives (the environment map and its bake).
- `shader-features.md`: the scene data a project enables — the feature catalog and the `PANDA_*`
  blocks, the names as a fixed contract, `shaderFeatures` of the project settings, how a feature is
  switched off (compile and compute; the blocks are always bound), the scene shaders compiled
  per project.
- `terrain.md`: the terrain: the asset, the LOD pyramid, brushes, flora, the terrain editor,
  physics, script API, and the path to open-world performance.
- `vegetation.md`: the vegetation surface of the engine: the crown and grass material contract
  (vertices, tiles, fields), what a tree or grass export has to look like, the impostor baker.
- `plugins.md`: modules (engine systems) and plugins (editor data), the engine and editor
  registries, the package layout and manifest.
- `instances.md`: worlds placed in worlds — one root per world file, an instance as an entry
  of a file and as entities of a world, what differs as a patch found at save time, derived
  ids, the template of a world asset, Apply and Revert, the stage of the editor, the script
  side, copies that are not entities.
- `export.md`: how a project becomes a game — the cook (what the game uses, from the start
  world; what is left out and how it is said), the pack and the files of a game (`AssetPack`,
  `GameFiles`), the check run of a built game.
- `physics.md`: the Physics module, the physics step, 3D bodies and joints (the wheel joint),
  the physics script API, what the vehicle models of PhysicsTest taught the API.
- `audio.md`: the Audio module: clips as assets, the mixer of the application on miniaudio
  (voices, buses, the listener), the application systems registry of the core, the editor part;
  what the world stage adds.
- `bindings.md`: other languages: where the mechanism lives (`PandaUI/bindings` and its README:
  the description of an API, the C ABI, a module per language; `PandaSDK/bindings`: the game
  API by the same steps), one language per project, a script class of another language, a
  language of projects as a folder of the SDK (`PandaSDK/languages`: C++, C, Swift, Rust, Zig), what
  the SDK packages and when, the editor side, what a change of the API asks of the languages
  ("When the API grows": read before a public header, a type of the API or a module with a
  script API is added), the limits, the checks and what is ahead.

## Plans

- `infrastructure.md`: the engine side of the infrastructure: the contract with the portal, the
  release workflow and the two download storages, the documentation build, editor auto-update,
  the Plugins tab, what the editor reports. The portal itself and the launch plan (repositories,
  secrets, the order of work) are documented in the private `panda-portal` repository.
- `networking.md`: the network layer of Fern: HTTP, WebSocket, UDP and TCP sockets, the state of
  the network; the system stacks, PandaAsync completions, secure defaults, `Bamboo::Net`, phases.
- `atmosphere.md`: the look of a landscape, what is ahead: what the sky of the air does not do
  yet, foliage as a lit mass (C), volumetric light (D); what else the Photon shader pack has to
  teach.
- `particles.md`: particles and copies of a world: the emitter on the GPU without state (a
  particle as a function of time, records of births, one draw per kind without a stream, quads
  of any particle material), the emitter on the copies a system places (each a still emission
  of its own seed and phase), an effect of a project on them (the falling leaves of a crown, the
  season from the parent of a material).
- `roadmap.md`: finished directions in one line each and what is ahead.

User-facing documentation shipped with the SDK is in `PandaSDK/docs/`; the same pages become the
documentation site (`context/infrastructure.md`, section 4).

## General invariants

- The engine is not released yet: backward compatibility, migrations and support for obsolete
  paths are not goals. User data must still survive (see `plugins.md`, decision 3).
- Clean and simple code matters more than keeping old temporary solutions.
- The game runtime does not depend on editor subsystems; the user of an exported game gets
  PandaSDK and the project, not the engine sources.
- The runtime consumes cooked resources, not authoring files (png, hlsl, json, gltf), from one
  pack (`export.md`).
- PandaUI is the retained-mode UI for both games and the editor (the whole editor chrome is
  built on it).
- The scripting ABI stays compact: large subsystems (PandaUI) are SDK libraries; only frame
  data, events and handles cross the ABI.
- The id of a built-in asset is named (`BuiltinAsset::…` in `StaticResources.hpp`) and means one
  thing forever — a contract with the files of projects: a new asset takes a new number, a
  retired one leaves its number unused. The engine blocks (`PANDA_*`, `ShaderBlocks.hpp`) take
  new fields at the end only; a block, a field, a feature or a system texture is never renamed
  (`shader-features.md`). The `MATERIAL_FIELDS` of a shader are its own to order: a material
  follows the fields its shader declares (`rendering.md`, "Material fields: the shader declares
  them"), and a field of a template is never renamed — the name is what a `.mat` keeps its
  value under.
