# What a project still cannot decide: what is ahead

The engine decides as little as it can of how a game is made (`vision.md`, "What follows for
decisions"). The sky went first: it is a material of the project. This is what is still decided by the
engine, and the mechanism that hands each thing over. What is finished moves to the document of its subject.

**A default of the engine is a file it gives, not a behaviour it has.** What the engine can do by itself, a
project gets as a file of its own to change: so control is handed over and nothing ready is taken away.

A project gets such a file in one of two ways:

- **from the template of a new project** (`PandaSDK/template`): what every game needs from its first
  minute, and no more. The sky is there;
- **on request, from a template of the SDK** ("New Shader from a template" below): what only some games
  need.

**The question of this plan is whose a thing is, the engine's or a project's.** Which project of ours holds
a copy follows from the answer and is decided nowhere here: a plan shaped by one project of examples would
describe that project, not the engine.

## A shader of a project has what a template has

- The variants the renderer swaps in — instanced, particle, shadow — are set in the code of the engine
  (`StaticResources.cpp`), so only its templates have them. A shader of a project is not drawn as one
  instanced draw, draws no particle that is a mesh, and casts the shadow of the mesh as it stands: what its
  vertex shader moves is not in the shadow.
- **One source, the variants compiled from it by a macro**, as the particle variant is made from the
  instanced one today. A variant is compiled only when the source declares it.
- The templates of the engine then keep no ability a shader of a project lacks, and their variant files go.

## New Shader from a template

- The editor makes a file from a template for an effect of the camera only. For a material the reference
  tells to copy the structures out of the resources of the editor by hand.
- A command writes a copy of a shader of the engine into `Assets/`: PBR, a sky, a fog, a particle. With the
  variants of a project shader the copy works wherever the built-in one does.

## The fog is a material, as the sky is

- It is a pass of the engine with its formula in `fog.frag.hlsl` and settings inside `SkyComponent`. A
  project cannot write another: the passes of its chain come after the exposure and the bloom and get
  `PANDA_POST` and four textures, not the camera, the sun or the light of the sky.
- The sky component names a material; the engine draws it where the fog is drawn now, with the blocks of
  the scene bound and the point of the world behind a pixel given. `FogSettings` and the fixed block go.
- The formula of today becomes a template of New Shader. The template of a new project gets none: a new
  world has no fog.

## Values a world gives to materials

- `MaterialSystemValues` is already a table of names: a field of that name takes the value in every
  material. Only the wind and the season write it.
- A component with a list of names and numbers, which a script may change too, writes it. The season is then
  the content of a project, and `SeasonComponent`, `SceneSeason` leave the core. The wind stays: its phases
  are accumulated by the engine.

## Vegetation belongs to a project

It is here because it is the largest standard implementation among the resources of the engine, not because
of any project that uses it.

- The crown, the grass, the seasons and the billboard of a far tree are a style of shading: the files of
  whichever project draws plants that way. They are not built into the engine, and a module is the engine
  too: this replaces the plan of a vegetation module.
- The template of a new project gets none of it. Whether the SDK gives these files on request, or they come
  with the plants a tool exports, is decided when the work begins.
- The engine keeps the mechanisms: the scattering of plants by the terrain, and the bake of a model into
  an atlas with the draw of its billboard.
- It needs the variants of a project shader and the values of a world, and three joints undone:
  - the bake copies the crown shader for its normals (`vegetation.md`, "The impostor"): the normal pass
    becomes one more variant of the shader of the project;
  - a glTF names the shader of a material by a built-in id: it has to name a file;
  - the far look of grass was fitted by pictures of the blade shader (`terrain.md`): fit it again after.
- The riskiest point: compare pictures of a forest and a meadow before and after, at every distance.

## Settings that do not exist

- **The window of a game**: its title, size and state are constants of `PandaRuntime/src/Runtime.cpp`. A
  section of `project.json`; the title is the name of the project by default.
- **Gravity**: the default of box2d and box3d, with no setting and no call.
- **Sound**: the names of the buses and the number of voices (`audio.md`, "Ahead").

## Smaller things

- The mono font is copied into every game, and a game cannot ask for it: it belongs to the resources of the
  editor.
- The template Lit is a second way to light next to PBR. Remove it, or keep it as a template of New Shader.

## What stays in the engine

- **The passes of a frame**: shadows, both occlusions, the light of the sky, bloom, auto exposure,
  antialiasing. A project would need targets of its own and memory between frames, a render graph in every
  project. They have settings.
- The tonemap: a chain of a project already takes it over (`handlesTonemap`).
- PBR and Unlit: the import of glTF and the sprites need a material to start with.
- The resources of the editor: they are the tool and reach no game.

## Order

The rights of a project shader and New Shader first, then the fog, then the values of a world and the
vegetation. The settings that do not exist at any time.
