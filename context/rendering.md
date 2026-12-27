# Rendering

The frame, the renderer Miren, the shaders and the materials. The light of the frame: `lighting.md`;
the data a project switches on: `shader-features.md`. For users:
`PandaSDK/docs/reference/shaders.md`, `PandaSDK/docs/guide/shaders.md`.

## The frame: one forward pipeline

There is one pipeline and no second one is planned.

- Several pipelines exist elsewhere to reach several graphics APIs and classes of hardware. Here Miren
  hides the API, and a project scales by its shader features: what is off is not compiled.
- Forward, because a material is a whole shader that computes the final color. A deferred pipeline
  would be a second contract for every material, and another one for transparency.
- There is no prepass. What works in screen space reads the depth of the last frame.

The order of a frame of a `WorldView`:

1. The light is fitted to the camera; the sky is drawn into its map when it changed.
2. The shadows of the sun and of the lamps.
3. The scene: color and emissive in RGBA16F, linear and not clamped, and depth. What the editor draws
   over the world goes into this pass.
4. The look (`PostprocessingPipeline`): ambient occlusion for the next frame, fog, exposure, bloom, the
   chain of the camera, tonemap, FXAA. The camera owns the look; `PostprocessingFrameInputs::setCamera`
   is the one place that maps it.
5. The UI.

- **The meshes of a frame are read once** (`RenderSystem::MeshList`): the hierarchy is walked there and
  nowhere else, and every pass culls the same list.
- **Entities of one mesh and one material are one instanced draw** in every pass, when the shader has an
  instanced variant (the templates of the engine have). `DrawUbo::instanceCopies` tells such draws from
  the copies a system scatters, which a shader may vary by place.
- **Blended surfaces** come after the opaque ones, the farthest first, tested against the depth and not
  writing it. They cast no shadow. Glass is `transmissionFactor` of the PBR material.
- Particles are drawn without a stream of instances: `particles.md`.

## Miren

- **A frame is a list of views (passes) in the order they were added.** An id of `Miren::addView` lives
  for one frame. Nothing names a view by a constant: a pass is made where its draws are, and whoever
  draws what another reads goes first. A view without draws still clears.
- **Inputs go by name** and are resolved against the program of the submit. What the program does not
  declare is dropped in silence, so a block may be given to every draw.
- Inputs of a view (`addViewInputUniformBuffer`) reach every draw of it: the camera, the light. An
  input of the draw wins.
- A frame holds 4096 draws; the rest is not drawn and the log says so.
- `TextureFormat` is appended to at the end only: cooked files hold the number.
- A volume texture has no mips, is no render target and is not read back.
- `MirenSmoke` checks what no scene shows.

## Compressed textures

- A texture of a project is BC7 in video memory, a quarter of RGBA8, for color and data alike.
  `compressed` of its settings switches it off for what must be exact. HDR and cube maps are not
  compressed.
- The cook makes the mips on the CPU, because a block format cannot have them made on the device.
- A device without BC7 (OpenGL, iOS) gets the same file decoded to RGBA8. `TextureCodec::applySettings`
  is the one place that turns a cooked file into creation data.
- A cooked file carries the time of its source and is made again when the times differ, older too.
- An image with nothing but red is cooked as R8.
- Ahead: ASTC for phones, BC5 for normals, BC6H for HDR.

## Shader toolchain

```
HLSL → expand the includes → slangc → SPIR-V → SPIRV-Cross → MSL | GLSL
D3D11: HLSL → expand the includes → compiled at run time
```

- Shaders are written in HLSL, for every system. No Vulkan SDK is needed: `slangc` is fetched by
  `scripts/fetch_shader_tools.sh` and ships in the editor, SPIRV-Cross is vendored inside `MirenTools`.
- Rejected: dxc (no builds for macOS), glslang (loses the names of the blocks), Slang straight to GLSL
  or MSL (the wrong GLSL, mangled names).
- `slangc` always gets `-matrix-layout-column-major`. `restoreUboTypeNames` gives the blocks the names
  the backends look for.
- A cross build takes the tool of a desktop build: `-DPANDA_SHADER_TOOL=<path>`.

### Includes

- **The includes are ours**, one mechanism for every backend: `MirenTools::expandHlslIncludes`. The
  compilers get one text. A file is looked for next to the including one, then in
  `Panda/resources/default-shaders/include`. Lines keep their names, so an error points into the source.
- The switches of the features (`PANDA_FEATURE_*`) stand before the first line of every shader.
- **A shader drops a fragment in one place.** A second `discard` or `clip` in the expanded text is an
  error of the expander: on Apple GPUs a discard in a later branch dropped the color and left the depth.
- `panda/lighting.hlsli` is the umbrella of a lit shader; its functions answer "open" for a feature that
  is off, so one source compiles in every project. A shader holds no copy of these functions.

### The engine blocks

- The blocks several shaders read (`PANDA_FRAME`, `PANDA_VIEW`, one per feature, `PANDA_DRAW`,
  `PANDA_POST`) are written once, as the structs of `ShaderInterface/ShaderBlocks.hpp`. The HLSL is
  generated from them and committed:
  `PandaSmoke --write-shader-includes Panda/resources/default-shaders/include`, then a rebake. The
  editor and `PandaSmoke` compare the two at start.
- A new field goes to the end. The generator refuses what cbuffer and std140 lay out differently.
- `SceneBlocks` assembles them once a frame and binds all of them to the view.

### Material fields

- A material holds exactly the fields its shader declares, in their order: the block is packed by it.
  `MaterialData::conformTo` makes it so, on load, on a change of the shader and in the cook. A field may
  therefore be added to a shader anywhere.
- For a shader of the engine the fields are those of its template, for a shader of a project its
  reflection. A template and the include in `panda/fields/` that declares its block are compared at
  start.
- A texture field nobody set is empty and draws its fallback: white, or a flat normal.
- A shader may have variants the renderer swaps in: instanced, particle, shadow. They declare the same
  block. The first two are one source (`panda/instance.hlsli`).

## Fields the world sets

- A field with a system name (`MaterialSystemValues`) takes its value from the world, whatever the
  material says: `windStrength` and `windGustiness` from the main wind, `seasonPhase` from the main
  season. The material tab shows it disabled with a link to the component.
- `SceneWind` and `SceneSeason` are applied by `WorldView::render`, so a world is drawn in its own.
- The phases of the wind are accumulated, not computed from the time: a change of speed does not make
  the picture jump.
- The strength of the wind is energy, not a lean: grass bends and does not lie down. Its signal is value
  noise; a sine reads as a machine.

## Parents of materials

- A material may name a parent and takes from it every field the two share by name and shape. It is made
  for a species: one material holds the season, every variation takes it.
- A field comes from the world, then from the material when it is its own, then from the nearest ancestor
  that has it as its own. The file holds the parent and the own fields only.
- Naming a parent keeps the look: equal values become taken, the others stay own.
- A chain is at most 16 long, and a circle is refused. A parent is found when its child is drawn, so a
  circle in files cannot recurse.

## Open items

In the order they should come:

1. **Skinned meshes and animation**: no skeleton at all.
2. **Antialiasing of geometry**: MSAA or a temporal resolve, one of the two. FXAA leaves what is thinner
   than a pixel crawling.
3. Local reflections and ambient: one environment serves the whole world; probes per room.
4. More than eight lamps: a grid of lights in view space, as data of the `lights` feature.
5. Color grading as fields of the camera.
6. The cost of a draw: a sort key by program, material and depth; the fields of a material are looked up
   by name for each draw; OpenGL and D3D11 set every input again.
7. Decals; levels of detail and occlusion culling for meshes.

On demand: refraction, contact shadows, depth of field, motion blur, anisotropic filtering, an HDR
display, reversed depth, debug views. The templates of the Terrain and Particles modules still copy
their blocks by hand.
