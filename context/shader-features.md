# Shader features

A project names the light data its materials need, in the `shaderFeatures` of `.Panda/project.json`. What
is off is not computed and not compiled. The catalog: `Panda/Renderer/ShaderFeatures.hpp`. What the
features compute: `lighting.md`. For users: `PandaSDK/docs/guide/features.md`,
`PandaSDK/docs/reference/shaders.md`.

It is a decision about a game, made before its content: shaders are written against it. It is not the
quality a player chooses; quality inside a feature is data, the settings of a project.

| Feature | What it does while on | Needs |
|---|---|---|
| `lights` | the ambient and the sun | |
| `lamps` | the nearest lamps, a loop over them in every lit pixel | `lights` |
| `shadows` | the depth passes of the sun and of the lamps that cast | `lights` |
| `occlusion` | the Occlusion Volume: bakes and a 3D texture | `lights` |
| `environment` | the sky drawn into its map, and the light baked from it | |
| `wind` | the phases of the wind, the wind fields of materials | |
| `ssao` | two passes over the depth of the frame | |

A feature owns one block `PANDA_<FEATURE>`, its system textures, the work that fills them, and its code in
the includes under `PANDA_FEATURE_<FEATURE>`. `lamps` alone has no block: the lamps were in
`PANDA_LIGHTS` before, and a block is never reshaped.

## The names are the contract

- The names of blocks, fields, textures, macros and features stay for every version of the engine from the
  first public release. A field goes to the end of its block, is never removed or renamed, and never
  changes its meaning. A new capability is a new block of a new feature.
- A name is written once: a block on its struct (`LightsUbo::NAME`), the rest in the catalog.
- **`PANDA_` is reserved.** A `cbuffer PANDA_…` written by hand fails the cook: it would compile and never
  be bound.

## How a feature is switched off

- **Compiled out.** The macros of the set stand before every shader: the set of the project in the editor
  and the export, every feature in the bake of the engine. The include of a block that is off is an
  `#error` naming the setting; `panda/lighting.hlsli` answers "open" instead.
- **Not computed.** `LightingSystem` leaves the data of an empty scene, makes no passes and releases the
  textures.
- **Still bound.** `SceneBlocks` gives every block and texture to the view, whatever the set. So a program
  compiled with more than the project has draws the same as one compiled without.

## The set of a project

- Dependencies are closed on reading. A project without the key has every feature; the template of a new
  project names `lights`, `lamps`, `shadows`, `environment`.
- The editor applies the set when the project opens and whenever its file is written or read again. The
  game gets it from its manifest and never reads `project.json`.
- **Scene shaders** are the shaders of the engine and of modules that read a feature
  (`Extensions::sceneShaders`). They are cooked for the project with its set and swapped in under the same
  id. Shaders that read no feature are only baked.

## Open items

- A feature added to the engine later is off for a project that lists its features.
- An include of the engine edited while the editor runs reaches the scene shaders at the next opening.
- The cost of a feature is read by switching it off: there is no GPU time per view.
- For weak phones: a scene drawn smaller than the screen, and a frame without the emissive target when
  nothing glows.
