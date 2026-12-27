# Rendering

Rendering contracts of the engine: Miren draw-call inputs and 3D textures, the shader toolchain,
system material fields and scene wind. Miren is the backend library (Metal, OpenGL/GLES, D3D11).
Code: `Miren/`, `MirenTools/`, `Panda/include/Panda/Renderer`, `Panda/resources/default-shaders`.

The light of a frame (shadows, the ambient occlusion, the Occlusion Volume, the environment map)
is described in `context/lighting.md`.

## The frame: one forward pipeline

The engine has ONE render pipeline, forward, and no second one is planned.

- **Why not several** (Godot's Forward+ / Mobile / Compatibility). Those exist to reach three
  classes of hardware through three graphics APIs. Here Miren already hides the API, and the
  scaling mechanism of a project is its shader features (`context/shader-features.md`): what a
  game does not need is not computed and not compiled in. A second pipeline would double every
  contract instead of removing work.
- **Why forward and not deferred.** A material is a whole shader the user may replace: it
  computes the final color of its pixel with the includes. A deferred pipeline would make every
  material write a G-buffer instead — a second, incompatible shader contract — and would need its
  own answer for transparency. Forward keeps one contract, works with transparency and with any
  shading model, and costs what the project's features cost.
- **What a screen-space technique reads.** There is no depth or normal prepass: the scene is
  drawn once. The screen-space ambient occlusion works from the depth of the frame that was drawn
  last (`context/lighting.md`); a technique added later (reflections, contact shadows) takes the
  same route or reads the scene after it is drawn.

**The meshes of a frame are read once.** A frame has many passes over the same world — the
scene, up to four cascades of the sun, up to eight tiles of the lamps, picking — and each used to
walk the registry and the hierarchy again. `RenderSystem::MeshList` (owned by the `WorldView`
that draws the world) is filled once, in `WorldView::render`, after the simulation of the
frame: for every runtime mesh, greyboxing primitive and
primitive of an imported mesh its world transform (the hierarchy is walked here and nowhere
else), its bounds and its resolved material. Every pass culls against its own frustum and
submits from the list (`MeshList::submit`).

**Entities of one mesh and one material are drawn together.** The list sorts its meshes by
kind once a frame — the mesh (a runtime mesh, a primitive shape, a primitive of an imported
mesh) and the material — and a kind of two or more is one instanced draw in each pass: every
entity is still culled on its own, the matrices of those in sight go to the transient buffer of
the frame, and `Renderer3D::submitEntities` draws them with the instanced variant of the
material's shader. The picking pass draws a kind the same way, the id of each entity coming with
its matrix (`ids_instanced.vert`). A kind is drawn so when its shader has an instanced variant
(`ShaderAsset::hasInstancedVariant`: the templates of the engine) and its vertex is the common
one, the only one the instanced depth and picking programs know; a blended kind stays sorted one
by one, and the one entity of a kind in sight — or what the transient buffer has no room for — is
drawn alone. The selection outline of the editor draws the selected entities one by one. A world
placed a hundred times costs a draw per mesh of it in each pass, not one per entity.

The draw block says what the instances of a draw are (`DrawUbo::instanceCopies`): x = 1 —
copies a system scatters (the trees and the tufts of a terrain, particles), which a shader may
vary by their places (the tone of a tree, the dissolve of a tuft by its distance); x = 0 —
entities drawn together, each as it looks alone, and a draw without instances.

The world systems of the modules (terrain, flora, particles) still submit for themselves in
every pass. What they draw many times — a tree of a
layer, a particle that is a world — is an `InstancedModel`: the meshes of an imported model or
of a world (the `MeshList` of its template), each at its place in the model, drawn with a
stream of instance matrices per place (`context/instances.md`).

**Particles are drawn without a stream of instances** (`context/particles.md`). A draw of them
(`Renderer3D::submitParticles`: a quad with a material, or a part of the `InstancedModel` of a
world) binds the values of the emitters of one kind (`PANDA_PARTICLE`, `Panda::ParticleUbo`) and
up to 128 records (`PANDA_PARTICLE_RECORDS`, `Panda::ParticleRecord`, 16 KB) and asks Miren for
`records × slots` instances with no buffer (`Miren::setInstanceCount`). The vertex shader takes
the index of the instance — the input of the semantic `PANDA_PARTICLE_ID` — and
`panda/particles.hlsli` computes its particle: the record is the index divided by the slots
(`particleMode.x`), the slot the remainder, and a slot without a living particle collapses to
a point. Miren draws every instance from 0, so the index needs no base: through Slang it is the
instance index of SPIR-V as it is (`SV_VulkanInstanceID` — Slang's `SV_InstanceID` subtracts a
base instance, which GLSL ES cannot read), and the GLSL is converted without the uniform of the
base (`support_nonzero_base_instance` off in MirenTools); the D3D11 bake compiles `SV_InstanceID`
itself. A quad whose material's shader has a particle variant (a template of the engine: lit
quads) is drawn by the variant, in the scene and the shadow passes; any other shader of a quad
material is a particle shader as it is, of the scene pass only.

**Blended surfaces** (a material with `alphaMode` 2). `MeshList::submit` draws the
opaque meshes first and then every blended one — a runtime mesh, a primitive, a primitive of an
imported mesh — from the farthest to the nearest by the middle of its bounds. A blended draw is
tested against the depth and does not write it (`MIREN_STATE_NO_DEPTH_WRITE`, in the three
backends): what is behind a pane stays in the depth buffer for the next pane and for everything
that reads the depth of the frame (the ambient occlusion sees through glass). It casts no
shadow. Glass is the `transmissionFactor` of the PBR material: the share of the light that goes
through the surface instead of being scattered by it. The surface then covers what is behind it
by `alpha × (1 − transmission × (1 − fresnel))` — a pane seen edge-on is a mirror — and, as the
blend of Miren is `color × alpha + behind × (1 − alpha)`, the shader divides its own light by
the share that stays, so a reflection on clear glass arrives whole. The glTF import reads
`KHR_materials_transmission` into it (and `KHR_materials_emissive_strength` into
`emissiveIntensity`).

**A world is drawn by a view of it.** `WorldView` (`Panda/Renderer/WorldView.hpp`) owns what a
picture of a world needs and the world itself does not: the HDR targets of the scene, the
renderers of the passes, the lighting fitted to the camera, the meshes of the frame, the
pipeline of the look. `render(world, camera)` is the frame; `develop` / `developInto` is its
look. The game has one view, the editor one for its viewports and one for each kind of preview;
every view makes its own passes, so any number of them draw in one frame.

**The passes of a frame are Miren views, made in the order they run.** `Miren::addView` takes
the description of a pass (`ViewDescription`: the target, the viewport, what entering it clears)
and answers with an id that lives for this frame; Miren executes the views in the order they
were added. Nothing names a view by a constant and nothing reserves a range of ids: a pass is
made where its draws are, by who owns its target, and whoever draws what another pass reads
goes first.

The order of a frame of a view:

1. The light is fitted to the camera (`LightingSystem::update`). The sky material is drawn into
   the environment map here when it or its sun has changed, and the light of the map is baked a
   frame later, each in a pass of its own (`context/lighting.md`, "The sky").
2. The shadow cascades of the sun, the shadow tiles of the lamps.
3. The scene: color (RGBA16F, linear light, not clamped) and emissive (RGBA16F), depth. What
   the editor draws over the world (the grid, the helper icons) goes into the same pass; its
   own passes (the selection mask, picking) follow.
4. `PostprocessingPipeline` (`WorldView::develop`): the ambient occlusion of this frame, for
   the next one → the fog of the world (`FogRenderer`, `context/lighting.md`, "Fog"; a world
   without fog runs no pass) → auto exposure → bloom (from the emissive target) → the chain of
   the camera (linear HDR) → the Tonemap → the antialiasing. What the pipeline takes from the
   view and the world of the frame is set in one place (`WorldView::postprocessingInputs`,
   `PostprocessingFrameInputs::setView`). The last two passes are the engine's:
   - the Tonemap (`tonemap.frag`) multiplies by the exposure of the camera (`2^exposure`),
     applies its curve (`Panda::Tonemap`: AgX — the default, ACES, Khronos PBR Neutral,
     Reinhard, none; `tonemapParams` of `PANDA_POST`), encodes sRGB and adds a dither of one
     display step (a sky gradient does not band in 8 bits);
   - the antialiasing (`fxaa.frag`, FXAA 3.11 quality) works on the display picture.
   The last pass goes where the caller says: into a texture of the pipeline (the editor
   composes its viewport from it) or straight into a target of the caller (`developInto`: the
   screen of a game, the display texture of a preview).
   A camera owns the look (`CameraComponent`: bloom, auto exposure, `tonemap`, `exposure`,
   `antialiasing`); `PostprocessingFrameInputs::setCamera` is the one place that maps a camera to
   the pipeline, the editor and the runtime call it.
5. What goes over the finished frame: the editor composite, the game UI, the UI.

The fullscreen passes of the pipeline (fog, exposure, bloom, the chain, the ambient occlusion)
draw into `PassTarget`s — an RGBA16F color texture with its framebuffer that follows the size
asked of it and adds its own view.

## Miren: uniform model

bgfx semantics: the inputs of a draw call are accumulated by name and resolved against the program
of the SUBMIT. A mismatch of the kind "inputs of one program while another one is active" cannot
be expressed. Public API: `Miren/include/Miren/Miren.hpp`.

- `addInputUniformBuffer(name, value, size)` and `addInputTexture(name, handle)` take no
  `ProgramHandle`. `submit(viewId, program)` receives the program as an argument; there is no
  `setShader`. A view is a pass of the frame being built (`addView`, above); one that got no
  draws is still entered when it clears something, so a pass that was declared clears its
  target.
- Name → slot resolution happens on the render thread during replay:
  `RendererI::addInput(program, input)` (`Miren/src/Miren/RendererI.hpp`); the backends take the
  program from `draw->m_shader`. Uniform blocks are std140 blobs.
- A draw pays for an input once, not per draw. An input carries a key — its name and type folded
  into a number when it is made (`PassInput::key`). `addInput` answers whether the program
  declares the input; what it does not declare is remembered per program in `RendererI` and not
  offered to it again (forgotten when the program is made again, `programChanged`). Metal
  resolves a name to its slots once per program (`MetalShader::inputSlots`, by the key) and
  keeps what the encoder holds in its slots (`RendererMetal::EncoderSlots`, by the memory of the
  input, emptied with every encoder): a slot that holds the input already is not set again, so
  the inputs of a view reach the encoder once per run of draws, not once per draw. OpenGL and
  D3D11 only skip what a program does not declare: a declared input is still looked up by name
  and set for every draw (open, below).
- `Miren: draws` of the profiler is what the draws of a frame cost the render thread, without the
  wait for the display. A draw there is about 1.6 µs on an Apple M-series core (and about as much
  again on the app thread that submits it): a thousand draws are 3–4 ms of a frame.
- View inputs: `addViewInputUniformBuffer(view, name, value, size)` and
  `addViewInputTexture(view, name, handle)` give an input to every draw of a view for the current
  frame (`Frame::m_viewInputs`, reset with the frame). A backend applies them to each draw of the
  view before the draw's own inputs (`RendererI::addInputs`), so a draw input of the same name
  wins for that draw. This is for what a whole pass reads — the camera, the lights.
- In the engine:
  - `MaterialAsset::bindFields()` is the only entry point that binds material fields (a material
    does not know programs); `MaterialAsset::bindTextureField(name)` binds one of its textures.
  - The scene blocks of the frame (`SceneBlocks`, `context/shader-features.md`): assembled once
    per frame from `WorldLightingData` (`Renderer3D::setLighting`, the material preview, the
    impostor bake) and bound by `bind(view)` as view inputs of the view the scene is drawn into
    — the camera, the block of EVERY shader feature and every system texture; every draw of the
    view reads them (Renderer2D and the modules bind nothing); a
    feature that is off arrives as the data of an empty scene. There are no per-shader flags and
    no per-feature checks: a backend takes an input the program declares and drops the rest
    without a message (Metal `inputSlots`, GL `GL_INVALID_INDEX`, D3D11 `findSlots`). The shadow
    depth passes get the blocks alone (`bindBlocks(view)` in `Renderer3D::begin`): the atlas is
    their render target.
  - A block is bound by the name its struct carries: `bindBlock(ubo)` (`ShaderBlocks.hpp`).
  - A program is resolved only where a variant is chosen: `ShaderAsset::getInstancedMirenHandle()`
    and `Renderer3D::bindShadowDepthProgram()`, which returns the program for `submit`.
  - `FullscreenQuad::submit(viewId, program)`.
  - Instanced draws go through one point, `Renderer3D::drawInstancedPrimitive()`.
- Deliberately not done:
  - PSO cache warm-up: only if the first draw call of a program starts to stutter.
  - An explicit facade (PSO, bind groups, command buffers). The point to revisit it is
    multithreaded command recording or a CPU-bound dispatch.

## Miren: 3D textures

Volume textures are implemented in all three backends (Metal, OpenGL/GLES, D3D11). The first
consumer is the Occlusion Volume (`context/lighting.md`, "Occlusion Volume": one RGBA8 volume of
(N·66) × 48 × (N·66) texels, chunk slots, a chunk uploaded as a single box).

### API (modeled on bgfx `createTexture3D`)

- `TextureCreate::m_depth` is the depth in texels: 0 is an ordinary 2D or cube texture, > 0 is a
  volume (`is3D()`). The data given at creation and to `updateTexture` is `m_depth` slices of
  width × height in a row; the texel index is (z·H + y)·W + x.
- `updateTextureRegion3D(handle, x, y, z, w, h, d, mem)` updates a box of the volume; `mem` holds
  w × h × d tightly packed texels, the slices along z in a row. Internally it is the same
  `UpdateTextureRegion` command with z and depth (a 2D region goes as z = 0, depth = 1) and one
  virtual `RendererI::updateTextureRegion` for both cases.
- Sampling in HLSL: `Texture3D name; SamplerState nameSampler;` →
  `name.Sample(nameSampler, float3 uvw)`. Filtering is hardware trilinear; the wrap mode applies
  to all three axes. Binding is the ordinary `addInputTexture(name, handle)`: the reflection of
  all backends and the toolchain (slang → SPIR-V → MSL/GLSL) do not depend on the dimension of
  the image.
- Restrictions of a volume. Asserted in `createTexture`: not a cube, not a depth format, no mips.
  A volume is also never a render target, cannot be resized and cannot be read back with
  `readTexture` (the backends log the unsupported call).
- The `RG8` format (two 8-bit channels; b = 0 and a = 1 when sampled) is appended to the END of
  `enum TextureFormat`: the numeric values are a contract with cooked textures. Metal
  `RG8Unorm`, GL `GL_RG8` / `GL_RG`, D3D11 `R8G8_UNORM`. No engine code uses it at the moment (the
  Occlusion Volume moved to RGBA8).

### Backends

- Metal: `MTLTextureType3D`, `descriptor.depth`, usage ShaderRead only. Upload is
  `replaceRegion:MTLRegionMake3D … bytesPerImage: rowPitch·height` through the shared helper
  `replaceVolumeRegion` (RGB8 is expanded to RGBA8, as for 2D textures).
- OpenGL: `GL_TEXTURE_3D`, `glTexImage3D` / `glTexSubImage3D` (available in GL 3.3 and GLES 3.0).
  `OpenGLShader::setTexture` receives the target of the texture (`OpenGLTexture::getTarget`):
  binding every texture as `GL_TEXTURE_2D` is wrong for cube maps and volumes.
- D3D11: `ID3D11Texture3D` (plus `ID3D11Resource *resource()` for `UpdateSubresource`), SRV
  `D3D11_SRV_DIMENSION_TEXTURE3D`, `D3D11_BOX` with front / back and `SrcDepthPitch`.

### Smoke test

`Miren/Smoke`, run by `scripts/miren_run_smoke.sh` (`.ps1` on Windows). Stage "volume texture":
a 4×4×4 RGBA8 volume whose texel (x, y, z) is (40 + 50x, 40 + 50y, 40 + 50z); the shader
`volume.frag` samples the point given in a UBO and fills the target. Checks, with a tolerance of
±4 out of 255:

- the center of texel (1, 2, 3): the order of the axes and of the slices;
- the midpoint between the slices z = 1..2: trilinear filtering;
- a 2×2×2 box written with `updateTextureRegion3D` changes only itself;
- a full re-upload with `updateTexture`.

## Compressed textures

A texture of a project lives in video memory block-compressed: BC7, 8 bits a texel — a quarter
of RGBA8 — for color and for data alike (RGB and RGBA, the alpha kept).

- **The setting.** `compressed` of the texture settings (`AssetInfo::TextureSettings`, the
  sidecar `.pmeta`; the Compressed row of the texture tab), on by default. Off for what must be
  exact: pixel art, a lookup table, a mask read by its exact values. An HDR map (`.hdr`,
  RGBA16F) and a cube are never compressed.
- **The cook.** The cooked file of a texture (`.Panda/Textures/<path>.ptex`,
  `AssetImporterBase::saveCookedTexture`) is a header and creation data: RGBA8 of mip 0, or BC7
  with every mip level after it (`TextureCreate::m_dataMips`). The editor compresses when it
  cooks (`TextureCompressor`, `Project/Import`): the levels are filtered on the CPU — a block
  format cannot have them generated on the device — in linear light for a color texture, and
  each level is encoded by `bc7enc` (`Vendor/bc7enc`, modes 6 and 1 with 16 partitions) with its
  rows of blocks shared out among the cores. The cook is derived data: it is redone when the
  source is another file than the one it was made from, when the file is of another version of
  the format, when `compressed` changed, and for a compressed texture when `srgb` changed (the
  mips depend on it). "Another file" is told by the time: a cooked file carries the modification
  time of its source and says so in its header (`AssetImporterBase::stampCookedTexture`), so a
  source of any other time — a newer one, or an older copy put back with its date — is cooked
  again; a file cooked before that rule is fresh while it is newer than its source, and gets the
  time then, without being compressed again. The first
  opening of a project compresses its textures once; the export puts the cooked files into the
  pack of the game as they are (`context/export.md`).
- **The device.** `Miren::TextureFormat::BC7` / `BC7_SRGB`: Metal on macOS and D3D11 create
  them (`MTLPixelFormatBC7_RGBAUnorm`, `DXGI_FORMAT_BC7_UNORM`) and upload the levels of the
  data; such a texture is shader-read only — never a render target, not updated, not read back.
  `Miren::isTextureFormatSupported` answers for the device: the OpenGL backend and the GPUs of
  iOS have no BC7 here, and there `TextureCodec::applySettings` (`Panda/Assets/Base`) decodes
  the texture to RGBA8 before it is created (`bc7decomp`) — the same file runs everywhere, at
  the old cost in memory. `applySettings` is the one place that turns a cooked texture and the
  settings of its asset into creation data, for the editor and for the runtime.
- **Pixels on the CPU.** `AssetHandler::readTexturePixelsRGBA8` (the script API behind the
  images of the game UI) decodes a compressed texture: it works, with the loss of the format
  in the pixels — an image that must be exact has `compressed` off.
- **One channel.** An uncompressed linear image that has nothing but its red channel — green and
  blue 0, alpha 255 in every pixel: an id map, a mask — is cooked as `Miren::R8`
  (`ensureTextureIsCooked` of the import): it samples the same (r, 0, 0, 1) and takes a quarter of
  the memory. R8 has no sRGB variant, so such a cook is redone when `srgb` is turned on;
  `TextureCodec::readPixelsRGBA8` gives the pixels back as RGBA8.
- **Ahead.** ASTC for iOS and Android instead of the decode; BC5 for normal maps (two channels
  at the same size, the third from the shader) and BC6H for HDR maps; a quality setting.

## Shader toolchain

The Vulkan SDK is not required, neither for the build nor for the editor. The chain:

```
HLSL → [MirenShaderTool expand: includes] → HLSL' → [slangc] → SPIR-V
     → [SPIRV-Cross inside MirenTools] → MSL | GLSL
D3D11: HLSL → [expand] → HLSL' is the cooked shader; D3DCompile at runtime (no tools needed)
```

- **Shaders stay HLSL.** Slang is a superset; the language is fixed by the contract of the D3D11
  runtime. slangc is ALWAYS called with `-matrix-layout-column-major` (matrix parity with dxc;
  the flags are kept in sync between `cmake/shader_bake.cmake` and
  `MirenTools::compileHlslShaderToSpv`).
- **slangc** comes as official Slang release binaries; assets are pinned for macOS and Linux
  (aarch64, x86_64) and Windows (x86_64). `scripts/fetch_shader_tools.sh` / `.ps1` download
  it into `Vendor/tools/slang/<platform>/<arch>/{bin,lib}` (the version and the sha256 are
  hardcoded; the folder is git-ignored). Symlink aliases are NOT copied: when bundling, the
  `copy_directory` command of CMake expanded them into full copies. The llvm library (~100 MB)
  is not needed, it serves CPU targets. The minimum is slangc + libslang-compiler.
- **SPIRV-Cross is vendored** (`Vendor/spirv-cross`, tag `vulkan-sdk-1.4.350.0`: the version of
  the CLI that the shaders were baked with before, so the output stays byte-identical; this was
  validated on 82 intermediates of the previous toolchain). It lives as a library inside
  MirenTools: GLSL (combined samplers and `fragVar` renames, as the CLI did), MSL and reflection
  (`CompilerReflection`, the same JSON).
- **The compatibility key is `restoreUboTypeNames`** (`MirenTools/src/MirenTools.cpp`): before
  conversion and reflection the type of every cbuffer is renamed to the dxc convention
  `type.<variable name>` (slang keeps the name of the variable; for dxc output the rename is
  idempotent). The GL backend (`type_` prefix), the Metal name resolution and the mapper of
  material fields rely on this convention and needed no change at all.
- **Baking** (`cmake/shader_bake.cmake`): expand with the host tool `MirenShaderTool`
  (`MirenTools/tool`) → slangc from `Vendor/tools` (otherwise from `PATH`; when it is missing the
  error says to run `fetch_shader_tools`) → conversion with the same tool. Cross builds (iOS) do
  not build the tool: pass `-DPANDA_SHADER_TOOL=<path>` to the one from a desktop build. The
  D3D11 build needs the tool as well (expand).
- **Linux OpenGL context.** Fern's GLFW backend requests OpenGL 3.3 core explicitly, matching
  the GLSL 330 generated by MirenTools rather than relying on the driver's default context.
- **The editor is self-sufficient.** slangc is bundled (`cmake/bundled_slang.cmake`, the
  mechanism of the bundled CMake) into `Contents/Resources/Tools/slang/…` and into the SDK
  package. `SystemTools::findSlangExecutable` resolves the path (bundle → SDK; `PATH` is not
  tried), and `EditorLayer::onAttach` injects it with `MirenTools::setSlangcExecutable`.
  MirenSmoke gets the path through the compile definition `MIREN_SMOKE_SLANGC`.
- **Windows.** The D3D11 build does not need slangc (it does need MirenShaderTool, for expand).
  slangc is looked up softly, for the editor bundle: exporting games for Metal / GL.
  `scripts/configure_panda_debug.ps1` and `scripts/configure_panda_release.ps1` take a `-Slangc`
  parameter.

### Includes

- The include mechanism is the engine's OWN, one for all backends and platforms (like fcpp in the
  bgfx shaderc): the compilers never see includes and receive self-contained text.
  `MirenTools::expandHlslIncludes(input, roots, prelude)` substitutes `#include "..."`
  recursively. A file is looked up next to the including file, then in the roots. Macros are not
  evaluated, so a file goes in at EVERY `#include`, under a generated include guard
  (`PANDA_INCLUDED_<n>`): the compiler's preprocessor, which knows the branches, takes the first
  occurrence that is live, and an `#include` under `#if` behaves as in C. A file that is being
  expanded right now (a cycle) is skipped. `#line N "name"` directives surround the insertions
  and are repeated after every `#else` / `#elif` / `#endif` (the compiler skips the `#line` of an
  include together with a false branch around it), so the errors of slangc and D3DCompile point
  into the sources; the names are relative, and cooked shaders contain no machine paths.
  `expandHlslIncludesToFile` writes only when the text changed: the chains of the editor and of
  the export live by mtime
  (`.Panda/Shaders/intermediate/<source>` is the expanded file; the `.spv` and the cooked shader
  derive from it).
- The expander is where the text of every shader of every backend passes, so the one rule of
  the source that no compiler holds is checked there: **a shader drops a fragment at one
  point**. A second `discard` (or `clip`) in the text of a shader and its includes is an error
  that names both places; macros are not evaluated, so the statements are counted whatever `#if`
  they stand under. The reason was measured on an Apple GPU (Metal): after a discard at the top
  level of a function, a discard nested in a later branch drops the color of the fragment and
  leaves its depth written — what is behind the dropped fragment is lost with it (a crown card
  dissolved by view fade showed the sky through the whole tree). Two discards at the top level,
  or the nested ones before the top-level one, drew correctly; one condition with every reason
  in it does not depend on which of these a driver gets right, and it lets a tile-based GPU
  settle the visibility of a cutout fragment before its shading.
- Root: `Panda/resources/default-shaders/include` (`#include "panda/…"`). The bake copies it into
  the generated root, from where it reaches the Resources of the editor and of the smoke test and
  the SDK (`default-shaders/include`). The editor and the export take the root from
  `AssetImporterBase::getShaderIncludeRoot()`. Editing any `.hlsli` rebakes all shaders (the glob
  is in DEPENDS; about 70 files, seconds).
- The `prelude` is text put in front of the shader: the feature macros
  (`ShaderInterface::featuresInclude`, `#define PANDA_FEATURE_<X> 1|0` per feature). Every
  compile has it: the editor and the export pass the macros of the project, the bake passes the
  committed `panda/features.hlsli` (every feature on; `MirenShaderTool expand <in> <out> <root>
  <prelude>`). A feature macro is therefore always defined, in any shader, from its first line.
- Files in `panda/` (the names are a contract, `context/shader-features.md`):
  - `features.hlsli`: generated, the macros of the bake; never included by hand;
  - `blocks/`: the generated blocks — `frame`, `view`, one per feature (`lights`, `shadows`,
    `occlusion`, `environment`, `wind`, `ssao`), `draw` and `post` (see the next subsection); a feature
    block carries the guard (`#error` when the project has the feature off) and the declarations
    of the feature's system textures;
  - the public includes of the features: `frame.hlsli`, `view.hlsli`, `lights.hlsli`,
    `wind.hlsli` (the block, `windNoise` and `windGustEnergy` — the gusts of the scene wind at
    a place), `environment.hlsli` (the block,
    `environmentDiffuse` and `environmentSpecular`), `shadows.hlsli` (the block, `sampleCascade`
    — the soft shadow or the tent, or a single tap under `PANDA_SHADOW_SINGLE_TAP` — and
    `sampleShadow`), `occlusion.hlsli` (the block, `volumeOcclusion` and `volumeSunStrength`),
    `ssao.hlsli` (the block and `sampleScreenOcclusion`);
  - `lighting.hlsli`: the umbrella of a lit shader — `view` + `lights`, and `shadows` /
    `occlusion` / `ssao` / `environment` when the project has them; `ambientLight` (the flat
    ambient plus the light of the map), `screenOcclusion`, `sceneOcclusion`,
    `occlusionSurfaceOffset`, `ambientOcclusion`, `sunShadow`, `shadowStrength`,
    `sunTransmittance` and `sunVisibility` degrade to "open" without their feature, so one
    source compiles in every project;
  - `draw.hlsli` (`PANDA_DRAW`: the matrices of a draw and the box of the mesh it draws —
    `meshBoxCenter`, `meshBoxHalf` in the space of the mesh, `meshBoxHalf.w` 1 when the mesh has a
    box; zero for a draw that is no mesh), `post.hlsli` (`PANDA_POST`);
  - `fields/`: the `MATERIAL_FIELDS` of the templates several shaders are bound with —
    `lit.hlsli` (the lit set: the body of a block), `veg_crown.hlsli` and `veg_grass.hlsli` (a
    whole block each); see "Material fields: the shader declares them" below;
  - `season.hlsli`: the seasons of foliage — `seasonTreeYear`, `seasonLeafYear`, `leafSeason`
    and `seasonShedding`, how fast a crown sheds at a time of the year (`context/vegetation.md`,
    "Seasons"; a particle shader of the falling leaves asks it, `context/particles.md`, §3);
  - `flora.hlsli`: `instanceTint`, the tone of a plant by the place it stands at;
  - `normal.hlsli`: `mappedNormal`, the normal of a surface under a normal map without tangents in
    the mesh — how the map lies is seen from the derivatives of the place in the world and on the
    map, of which only the directions are taken: the map holds at any distance;
  - `coverage.hlsli`: what a cutout surface decides about a fragment by — `textureMip` (the mip
    of a texture at the pixel), `maskAlpha` (the alpha of a mask as its cutoff has to see it at
    that mip: every masked pass, color and shadow, of foliage and of billboards) and
    `viewFadeDissolves` (a card seen edge-on dissolves: crowns and grass);
  - `foliage.hlsli`: a crown as a volume of leaves — what of the sun reaches a leaf through its
    own crown and where the way of that light leaves the crown, for the mesh of a crown and for
    its billboard (`context/vegetation.md`, "The crown as a volume");
  - `brdf.hlsli`: the surface model — GGX with the height-correlated Smith visibility,
    `shadeLight(…, diffuseAlbedo, …)` for a light (PBR passes `albedo / PI`; foliage and
    billboards pass the raw albedo, which is the energy convention of the world: the lit,
    terrain and grass shaders use a raw N·L), `shadeAmbient` for the surroundings (multiple
    scattering kept, the specular part occluded by `specularOcclusion`), `environmentBrdf`,
    `filterRoughness` (the roughness a pixel needs so that a highlight on a curved or
    normal-mapped surface does not sparkle).

  Shaders hold no copies of these functions. The impostor billboard keeps its own
  `billboardSunVisibility` (the chord of self-shadowing) on top of the shared ones.
- Project shaders use the same includes (`#include "panda/lighting.hlsli"`); the SDK page is
  `PandaSDK/docs/reference/shaders.md`.

### The engine blocks: the source of the layout

- The blocks declared by several shaders — `PANDA_FRAME`, `PANDA_VIEW`, the feature blocks
  (`PANDA_LIGHTS`, `PANDA_SHADOWS`, `PANDA_OCCLUSION`, `PANDA_ENVIRONMENT`, `PANDA_WIND`,
  `PANDA_SSAO`), `PANDA_DRAW` and `PANDA_POST` — are described ONCE, by the C++ structs of
  `Panda/include/Panda/Renderer/ShaderInterface/ShaderBlocks.hpp` (`FrameUbo`, `ViewUbo`,
  `LightsUbo`, `ShadowsUbo`, `OcclusionUbo`, `EnvironmentUbo`, `WindUbo`, `SsaoUbo`, `DrawUbo`,
  `PostUbo`).
  They are PODs that follow the cbuffer / std140 rules and are bound as bytes. A struct carries
  the name of its block (`NAME`): `bindBlock` binds by it, the generator writes the `cbuffer`
  and derives the file from it. The meaning of the fields is in the comments of the structs. The
  feature catalog (`ShaderFeatures.hpp`) names the macro and the system textures of a feature.
- `SceneBlocks::assemble(WorldLightingData)` is the only place that assembles the scene blocks
  (`XUbo::from`): Renderer3D once per frame, the material preview, the impostor bake. `PANDA_FRAME` is bound by `MaterialAsset::bindFields()` with the fields of every material
  draw, so the time reaches postprocessing passes and previews too.
- The blocks local to one pass (`MATERIAL_FIELDS`, `SHADOW_MASK`, `BLOOM_*`, `HELPER_*`,
  `BAKE_*`, `ENVIRONMENT_BAKE`, `SSAO_PASS`) are not generated; `Std140Buffer` packs the dynamic
  layouts.
- The generator `Panda::ShaderInterface` (`generate` / `writeIncludes` / `checkIncludes`) reads
  the Rain metadata of the fields (`RAIN_FIELDS`: Rain gives the name, the offset and the type,
  and for C arrays the element type and the length, `FieldInfo::elementTypeId` / `count`) and
  writes a `cbuffer` by the packing rules: scalars go four to a register; `float4` / `uint4` /
  `int4` / `float4x4` and arrays start at a multiple of 16; the size is a multiple of 16. Only
  the types that cbuffer and std140 lay out identically are supported (`float2`, `float3` and
  arrays of scalars are rejected). The offset of every field is checked against C++: a forgotten
  `alignas(16)` after a scalar is a generation error.
- Rain stays a serialization and reflection library and nothing else: the HLSL generator lives
  in Panda, Rain only provides the metadata. glm types in Rain:
  `Panda/include/Panda/Serialization/GlmCoders.hpp` (a vector or a matrix is an array of
  components).
- The generated files are committed: the bake and cross builds need no host tool for them.
  Regeneration (on Windows the executable is `bin\PandaSmoke.exe`):

  ```
  bin/PandaSmoke.app/Contents/MacOS/PandaSmoke --write-shader-includes \
      Panda/resources/default-shaders/include
  ```

  Freshness: the editor at startup (`LOG_ERROR_EDITOR`) and PandaSmoke (its first test) compare
  the files in Resources with the generator output byte for byte (CRLF is normalized).
- Changing a block = edit the struct + regenerate + rebake. New fields go to the END only, a
  field is never removed or renamed: the names are the contract of every project shader
  (`context/shader-features.md`).

### Material fields: the shader declares them

- `MATERIAL_FIELDS` is packed by `MaterialAsset::buildFieldsUbo` in the order of the fields of
  the MATERIAL (std140, textures skipped), so a material has to hold exactly the fields its
  shader declares, in the order the shader declares them — a field missing in the middle shifts
  every value after it. One operation makes it so: `MaterialData::conformTo(reference)` — the
  fields of the reference in its order, each with the value the material had under that name
  (the same type, or a vector for a color and back), the default of the reference otherwise;
  fields the reference does not have go.
- The reference is what the shader says: for a built-in shader — the fields of its template
  (`ShaderTemplateRegistry`, `AssetHandlerEditor::builtinShaderFieldTemplate`); for a shader of
  the project — its reflection (`ShaderReflectionDataMapper::toMaterialData`: the members of the
  block in declaration order, then the textures). The editor conforms a material when it loads
  it, when its shader is changed or compiled again (its sources or the shader features of the
  project changed: the loaded materials on it, `AssetHandlerEditor::conformMaterialsOf`), at
  the import of a model and when the export cooks it (`MaterialAsset::updateFields`); the form
  of an open material follows its fields. A `.mat` written under an older set of fields is
  therefore read right, and a field may be added to a template or to a project shader anywhere.
- A `.mat` omits runtime fields (`AssetsMapper::toFileDto`). The game has no reflection, so
  its cooked `.pmaterial` keeps every slot in order (`AssetsMapper::toDto`). A runtime slot
  starts with a zero value or empty texture of its type. The renderer fills it on the draw.
- A texture field of a template is empty: the default of a field is what a `.mat` that does not
  name it gets, and what a material tab shows for it — "None", not a texture of the engine that
  has no file to show. A field without a texture is drawn with its fallback
  (`MaterialAsset::bindFields`: white, a flat normal for `normalTexture`), so an empty field
  and the placeholder draw the same. The built-in materials of the engine name what they draw
  with themselves (the studio picture of the default sky, the checker of a primitive).
- A template whose block several shaders declare (the stages of a program, an instanced variant,
  a shadow variant, the impostor passes) has ONE declaration of it, a file of `panda/fields/`
  that all of them include. `StaticResources::checkTemplateFields(includeRoot)` compares those
  files with the templates — names, types, order — at the start of the editor
  (`LOG_ERROR_EDITOR`) and in PandaSmoke: a field added to one side alone is an error at once,
  not a shifted block found by eye. The templates of the Terrain and Particles modules and the
  billboard shaders still keep hand copies of their blocks (open).
- A shader may name variants the renderer swaps in (`ShaderAsset`): the instanced one
  (`setInstancedVariant` — a draw of instances), the particle one (`setParticleVariant` — a draw
  of particles) and the shadow one (`setShadowVariant` — the depth pass of a caster whose
  geometry or coverage the built-in depth shaders cannot reproduce: the billboard of an
  impostor, a crown that drops its leaves; `getShadowMirenHandle(variant)` takes the depth
  variant of the instanced or the particle variant for such a caster). A variant is bound with
  the fields of the material, so it declares the same block.
- The instanced and the particle variant of a template are one vertex source. It reads its
  instance through `panda/instance.hlsli` — `PANDA_INSTANCE_INPUTS` in its input,
  `instanceMatrix(input)` for the matrix: the four rows of the instance stream, or, where the file
  of the particle variant defines `PANDA_PARTICLE_VARIANT` before it includes the instanced one,
  the index of the instance and the matrix of its particle (`particleMatrix(particleOf(id))`). The
  lit, PBR, crown (with its shadow), grass and depth shaders of the engine have both variants.

### Why this design

- dxc has NO official macOS builds and no brew formula, and building it from source (it is an
  LLVM fork) proved unreliable; the Vulkan SDK was the only channel to get it.
- glslang was rejected: it loses the names of UBO variables (`_88`), which breaks the Metal name
  resolution.
- Direct Slang → GLSL does not fit (Vulkan style, not GL 3.3), and direct Slang → MSL mangles
  names and requires MSL 2.3. So SPIR-V stays as the intermediate format (and is the input of a
  future Vulkan backend).
- `slangc -I` as the include mechanism was rejected: the D3D11 bake has no compiler, so a second
  mechanism would be needed anyway. An X-macro in C++ and an HLSL parser in CMake as the source
  of the UBO layout were rejected too (unreadable; complex and not reusable).
- Plan B, if Slang stumbles on user HLSL: own builds of dxc + spirv-cross in GitHub Releases.

## System material fields

`Panda::MaterialSystemValues` (`Panda/include/Panda/Assets/MaterialSystemValues.hpp`) is a
registry of name → value (float / uint / Vec4) with a hint ("where the value is controlled from")
and a `version()`. A material field with a system name is set by the ENGINE; the registry
resolves it.

- `resolve(field)` returns the value with the override applied (the types must match, otherwise
  the value of the material is used). `MaterialAsset::buildFieldsUbo` and the material view of
  the inspector use it.
- `isSystem(field)` and `hint(name)` serve the UI. The cached field UBO of a material is
  invalidated by `version()`. `set()` deduplicates by value, so it can be called every frame.
- The material tab (`PandaEditor/src/UI/Documents/CoreAssetEditors.cpp`): a system field shows
  the actual value and is disabled (opacity 0.55). Under it there are the hint and a link button
  (`ButtonStyle::Link`) named after the component of the world the value comes from: it selects
  the entity of the main one (`MaterialSystemValues::component(name)` →
  `editorHost().showMain(component)`; "Wind").
- The system values of today are `windStrength` and `windGustiness`, published by the scene wind
  (two sections below), and `seasonPhase`, published by the scene season (the section after it).

## Parents of materials

A material may name another as its parent (`parent` of the `.mat`, an asset id; as the variants
of Unity's materials) and take from it every field the two share by name and shape, whatever
their shaders. The case it is made for: the crowns of the variations of a tree species take the
season from one crown material of the species, and the fall of its leaves can take it from there
as well (`context/particles.md`, §3).

- **A field is resolved** from the world first (a system field, the section above), then from the
  material when the field is its own (an override), then from the nearest ancestor that has it
  as its own, then from the value of the farthest ancestor that has it at all
  (`MaterialAsset::resolve`, `valueOf`). A vector and a color are one shape; a runtime field is
  neither taken nor given. A chain is at most 16 materials long (`MAX_PARENTS`); a parent that
  would close a circle is refused (`setParent` answers false; `takesFrom`).
- **Own or taken** is `MaterialField::inherited`. The file of a material with a parent holds the
  parent and its own fields only — a field the file does not name is taken
  (`MaterialData::conformTo` marks it so) —; a material without a parent holds all its fields
  (`AssetsMapper::toFileDto` writes either).
- **Naming a parent** (`MaterialAsset::setParent`; the Parent row of the material tab) keeps the
  look: a field whose value is what the parent gives becomes taken, the others stay own.
  **Clearing it** copies what was taken into the material. An edit in the tab makes a field own;
  an own field is marked as an override of an instance is, and Revert of its context menu hands it
  back to the parent. The tab of a child follows the edits of its ancestors
  (`AssetEditor::outdated`).
- **The block of fields** of a child is built again when an ancestor changes: `parentsStamp()`
  mixes the ancestors and their versions, and only a material with a parent computes it. A parent
  is found when its child is drawn (an `AssetRef`), not when the child is loaded, so a circle
  written into files cannot recurse.
- **The cook** writes a child as the editor loads it — all its fields, a taken one with
  `"inherited": true`, and the parent, which the references of the export follow (a parent goes
  into the game with its child).
- **The import** of a glTF takes the parent its material names (`extras.panda.parent`,
  `PandaSDK/docs/reference/gltf.md`): a new material holds as its own the roles of the glTF spec and the
  fields the file sets, and takes the rest; a material made before keeps its overrides, and one
  made before without a parent takes the parent as if it were named in the tab.

## Scene wind

`Panda::SceneWind` (`Panda/include/Panda/Renderer/SceneWind.hpp`) is the wind of the scene, one
per application.

- Settings (`SceneWindSettings`): `strength`, `speed`, `gustiness`, `directionDegrees` (the
  default 0° is +X). In a world they are the main `WindComponent` of it (`World::wind`: the
  `windComponent` of an entity, the Wind section of its inspector); a world without one is calm.
  An application without a world keeps its own settings.
- A world brings its wind into its frame: `WorldView::render` calls `SceneWind::apply` with the
  wind of the world it draws, so what a world draws is drawn in its own wind and no layer has to
  remember it. `EditorLayer::onAttach` also applies the wind of the loaded world right after
  `loadInitialData` (before `applyDockLayout` and before the first frame: the material tabs of the
  layout must show the values of the world). An application without a world applies its own
  settings before it renders.
- `apply()` publishes `windStrength` and `windGustiness` to `MaterialSystemValues` (the
  `veg_crown` and `veg_grass` templates have these fields). `windStrength = 0` switches the wind
  branch off: in calm, and in the impostor bake, where `FloraImposter` mutes the wind through the
  registry.
- The phases are ACCUMULATED, lazily, in `phaseVector()` from `Application::getTime`: the first
  call of a frame advances them by dt (clamped to 0.05 s), later calls see the same time. So a
  change of Speed does not teleport the picture. They wrap with `fmod` 3003 (= 3 × 7 × 11 × 13),
  the period of the value noise of the shaders.
- `phaseVector()` goes to `PANDA_WIND.sceneWind` (the `wind` shader feature, `WindUbo` →
  `panda/wind.hlsli`): xy is the direction (XZ), z the travel of the gust wave (m), w the flutter
  time. With the feature off the wind is calm at its source: `apply()` keeps a strength of zero
  (the `windStrength` system field included) and `phaseVector()` does not advance, so the wind
  block, the vegetation templates and the terrain grass all stand still.
- `TerrainFlora` accumulates no phases of its own, it takes `SceneWind`: `windParams` is the
  direction, the strength × the `windInfluence` of the layer and the flutter time; `timeFade` is
  the travel, the fade distances and the gustiness in w.

### Strength model: three layers

Shared by `veg_crown` (frag and vert), `veg_grass` (vert) and the terrain `grass.vert`.

1. `envelope`, the global envelope: value noise over time (flutter time / 13 and / 33, periods of
   about 6 and 15 s). The whole scene strengthens and calms together.
2. `local`, a wave that travels through the world along the flow (value noise of 11 m and 21 m,
   divisors of 3003). It is centered and deflects the strength around the envelope.
   `gust = saturate(envelope + local)`; gustiness sets the depth of the lulls and the swing of
   the deflections (0.4 + 0.6·g).
3. Per-element flutter: the phase comes from a hash (a leaf: the random value of its tile; a
   card: its id; a `veg_grass` blade: its position; a terrain tuft: `iParams`) on flutter
   time × 2 and × 5 (periods 6006 and 15015; the terrain tuft uses × 1 and × 2, periods 3003 and
   6006). A gust drives the amplitude (0.12 + 0.88·gust).

Strength drives the ENERGY, not the lean: the lean saturates, so grass bends but does not lie
flat. The signal is value noise: a sine reads as machine-made waves, white noise as jitter.

## Scene season

`Panda::SceneSeason` (`Panda/include/Panda/Renderer/SceneSeason.hpp`) is where in its year the
world drawn is: a phase in 0..1 (0 — spring begins, 0.25 — summer, 0.5 — autumn, 0.75 —
winter). In a world it is the `year` of the main `SeasonComponent` (`World::season`: the
`seasonComponent` of an entity, the Season section of its inspector); a world without one stays
in summer. `WorldView::render` applies it for the world it draws and `EditorLayer::onAttach` for
the loaded one, as they do the wind; `apply()` publishes the system field `seasonPhase`, which
the crown template has, and the foliage that has seasons lives by it
(`context/vegetation.md`, "Seasons"). Scripts have no call for the year yet (open there).

## Open items

- A draw is still expensive on the way to the GPU: Renderer3D looks the render traits of a
  material up by field name for every draw (`MaterialAsset::alphaMode`, `isDoubleSided`; with
  parents the lookup walks the chain). With the mesh list the
  passes no longer pay for the registry; this is what is left of the cost of a shadow pass on
  the app thread.
- Antialiasing is FXAA alone: geometry thinner than a pixel still shimmers. MSAA needs
  multisampled targets in the three Miren backends; a temporal resolve would also hide the grain
  of the soft shadows and of the ambient occlusion.
- The depth buffer is a standard one (near 0 → far 1): reversed depth would keep precision at a
  distance for everything that reads it.
- Glass does not bend or tint what is behind it (that needs the opaque scene as a texture and
  a second blend), and two blended surfaces that cross are sorted by their middles only.
- OpenGL and D3D11 still look a declared input up by name and set it for every draw of a view
  (Metal does neither, "Miren: uniform model"): the same two steps — slots by the key of an
  input, and not setting what the device holds already — are to be made there and measured on
  their systems.
- Shader toolchain: the Windows path (the soft lookup of slangc, `-Slangc`, the D3D11 bake
  through `MirenShaderTool expand`) has not been verified on Windows.
- 3D textures: the smoke test has verified them on Metal only (the default build). The next
  planned consumers are a 3D LUT of the tonemap and fog froxels.
- The shaders of the example projects have not been moved to the includes; they declare the
  shared blocks by a prefix.

## What a complete frame still lacks

The audit of November 2026: what a game expects of a renderer and this one does not have, in
the order it should come. The frame itself is whole — an HDR forward pass with a physically
based material, the light of the sky, soft shadows of the sun and of the lamps, screen-space
occlusion, glass, bloom, exposure, a tonemap; what is listed is what stands next to it.

Before anything else (each changes what every scene looks like or costs):

1. **Compressed textures.** `Miren::TextureFormat` has no block-compressed format: every color
   texture is RGBA8 in video memory (a scene of five scanned props takes 0.9 GB). BC7/BC5 on
   desktop and ASTC on Apple and mobile GPUs, encoded at cook time, with the mips in the file.
2. **Antialiasing of geometry** (low priority). FXAA smooths edges that exist; a wire or a far
   railing thinner than a pixel still crawls. Either MSAA (multisampled targets and a resolve
   in the three backends; the forward pass makes it natural) or a temporal resolve (motion
   vectors, a history buffer, a jitter), which would also take the grain of the soft shadows and
   of the occlusion and let both run with a smaller budget. One of the two, not both.
3. **Skinned meshes and animation.** There is no skeleton: a character cannot move. Import of
   skins and clips from glTF, a pose at run time, skinning in the vertex stage of the scene and
   of the depth passes (`context/roadmap.md`, "Skeletal animation"). The largest hole, and not a rendering
   one alone.

Done from this list: the fog (`FogRenderer`: a height fog lit by the world and shaded by the
Occlusion Volume). Not planned until a scene asks for it:
anisotropic filtering (a sampler state in the three backends and a number in the texture
settings; a floor seen at a low angle blurs a few meters away without it).

Then (each widens what kind of scene works):

6. **Local reflections and local ambient.** A room reflects the sky of the world and is lit by
   it: there is one environment for the whole world. Reflection probes (a box-projected cube per
   room, baked with the pass that bakes the environment atlas) give both the reflection and the
   ambient of a place; screen-space reflections add what is in view on top.
7. **More than eight lamps.** The lamps of a frame are the eight nearest to the camera, the same
   for every pixel. A grid of light lists in view space (clustered forward) lifts the limit
   without a second pipeline; it is a new system texture of the `lights` feature.
8. **Color grading.** The look of a game is set after the tonemap curve: white balance,
   contrast, saturation, a lookup table. It belongs to the Tonemap pass as fields of the camera
   (3D textures exist and wait for it).
9. **The cost of a draw.** Opaque surfaces are drawn kind by kind, in no order of depth: no
   front-to-back order for the depth test to reject hidden pixels, and the kinds of one material
   are not grouped. A sort key per draw (program, material, depth) in `MeshList` is cheap and
   removes both. A frame holds at most 4096 draws (`MAX_DRAW_CALLS` of Miren): what is over it
   is not drawn, and Miren logs it every frame.
10. **Decals** (a bullet hole, a puddle, a road marking): projected boxes over the opaque scene.
11. **Levels of detail and culling by occlusion** for meshes: a world of many props draws all
    of them at full detail whenever they are in the frustum.

Later, and only on demand: refraction and tint of what is behind glass, contact shadows, soft
shadows of lamps, depth of field and motion blur, volumetric light (`context/atmosphere.md`),
water, lit and soft particles, a render scale apart from the window, an HDR display output,
reversed depth, debug views of the frame (albedo, normals, occlusion, cascades, overdraw).
