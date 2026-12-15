# Particles and copies of a world

The aim: an effect or a tree costs as little in a forest of thousands of copies as alone in a
world — a draw per kind of thing, no work of the CPU per particle, no entity per copy. One
emitter, and one rule for what of a placed world its copies have. By "Mechanisms in the engine,
looks in the projects" (`vision.md`) the emitter is a mechanism and an effect is the content of a
project (§3).

## 1. The emitter: on the GPU, without state

- **A particle is a function of time.** Where a particle is, whether it lives, how it is turned,
  its size and its color are computed in the vertex shader (`panda/particles.hlsli`) from its
  record, its slot and the clock. The CPU keeps no particle and does no work per particle.
- **Records** (`Panda::ParticleRecord`, `ShaderBlocks.hpp`): runs of particles born from one
  source. The emission by the rate numbers its particles by the clock — particle k is born at
  k × step — so the pieces of one emission never repeat a particle. A burst (`emit` / `emitAt`)
  is born at once, numbered from 0 under a seed of its own, with its tint and the part of the
  texture. An emitter that moves while its particles live in the world leaves a piece of trail
  per frame: the births of the frame spread from where it stood to where it stands. A still
  emitter, or one whose particles live in its own space, grows one run. Past 256 runs of the
  emission the two oldest pieces of the trail become one; a run goes when its last particle is
  dead.
- **The cap** (`maxParticles`) keeps the newest particles of the emission; a burst gives at most
  what the particles of the living bursts leave of it.
- **The clock** is the system's own, per world (steady time, a step of at most 0.1 s), running in
  the editor too. An emitter that appears playing is full at once — its emission has always gone
  on; one started later starts from now. A start and another rate begin a new emission under a
  new seed, a stop lets what the emission gave burn out; switching `worldSpace` begins the
  particles anew in the other space.
- **The same records give the same particles**: the random values of a particle are hashes of
  its number and the seed. A changed value applies at once to the particles alive.
- **The classic motion** (`particleOf`): a cone around the +Y of the source (taken at birth where
  the particles live in the world), the birth sphere, the speed and its spread, gravity, the
  turbulence (the closed double integral of two waves), the size and the color over the life
  times the tint of the record; turned along the flight, by a spin of its own, as the source
  stands, or facing the camera (the default). The hash channels 0–12 are the classic motion's;
  a particle shader of a project takes its own from 16 on.
- **What a particle is**: a quad drawn with the material of the emitter — the module's particle
  material (unlit, its texture × the color, blended) when it names none —, or a world
  (`world`), whose meshes keep their materials and are drawn with the particle variants of their
  shaders.
- **Limits**: no collisions, no sorting of blended particles within a draw, no state on the GPU.

## 2. One draw per kind

- **Kinds.** Emitters with equal values (the bytes of `ParticleUbo`), one material and one world
  are drawn together, in every pass the particles are drawn in. Each record is culled per pass by
  the sphere its particles stay in (the reach of the emitter — given, or from its motion — and
  the extent of a particle), and the records in sight are drawn by their counts: a record that
  holds at most half the slots of a draw starts the next one. A draw takes 128 records
  (`PANDA_PARTICLE_RECORDS`, 16 KB).
- **A draw has no instance stream** (`Miren::setInstanceCount`): the index of the instance
  (the semantic `PANDA_PARTICLE_ID`) divided by the slots of the draw is the record, the
  remainder the slot. Miren draws every instance from 0; through Slang the index is the instance
  index of SPIR-V as it is (its `SV_InstanceID` subtracts a base instance OpenGL ES cannot read),
  D3D11 compiles `SV_InstanceID` itself.
- **Passes.** Quads of an opaque or masked material, and world particles, are drawn with the
  world and cast shadows where the shader has a particle variant; quads of a blended material go
  after the opaque world.
- **Variants** (`ShaderVariant`: plain, instanced, particle). An instanced template reads its
  instance through `panda/instance.hlsli` (`PANDA_INSTANCE_INPUTS`, `instanceMatrix(input)`): a
  matrix of the stream, or — its particle variant file defines `PANDA_PARTICLE_VARIANT` and
  includes the instanced one — the matrix of a particle. The lit, PBR, crown (with its shadow),
  grass and shadow depth shaders of the engine have them; a mesh whose shader has no particle
  variant is left out of a world particle, as one without an instanced variant cannot be drawn as
  instances.
- **Where it lives.** The drawing — `Renderer3D::submitParticles`, the blocks, the includes, the
  variants — is in the core, next to `InstancedModel`; the module has the component, its
  inspector, the script table, the runs and its particle material.

## 3. An effect is the content of a project: the falling leaves

The engine draws no falling leaves. A landscape that wants them builds them on the mechanism,
and what it takes is the measure of the mechanism:

- **A particle shader of the project** (a `*vert.hlsl` + `*frag.hlsl` pair) and a material per
  species. The fall material names the crown material of the species as its parent
  (`context/rendering.md`, "Parents of materials") and takes the season from it — the season is
  set in one place, for the crowns of the variations and their leaves at once; its own value is
  the length of a leaf.
- **A tree is a world**: its model and an emitter in its crown, stretched to the shape of the
  crown (the scale of the emitter), its `emitRadius` the radius, its rate and life from the size
  of the crown. A terrain layer places the world (§4): every tree is a copy with an emission of
  its own.
- **The shader asks the season** how fast the crown of the tree sheds at its year —
  `seasonShedding(seasonTreeYear(place))` of `panda/season.hlsli` — and leaves a slot empty by
  that share, so the fall begins with the first leaf that leaves the crown and ends with the
  last; a falling leaf takes color B by the share of those that fall then. Its slots are born in
  the ball of the crown from the record of the copy (`particleRecord`: where it stands and how
  large it is), its lots from 16 on; the scene wind, the lighting includes of a leaf and
  `instanceTint` are those of the crown.
- **The cost** is the one the engine's own pass had where the leaves fall; where no crown sheds,
  it is a draw per model of a tree whose every slot the vertex shader drops — within the noise of
  a frame in a forest.

## 4. Copies placed by a system: instances, not entities

- A system that places a world many times — the trees of a terrain layer, the particles of an
  emitter — keeps instances and makes no entity. What of the world its copies have is decided
  by the kind of a component: `ComponentType::copies` (`context/instances.md`, "Copies that are
  not entities"). The meshes and the marks are kept; the colliders and the emitter are given the
  copies; the system names no kind — the terrain does not know of the particles.
- **An emitter on copies** (`Particles::placeCopies`): the emitter as it is when its group is
  placed, a still emission per copy that has always gone on — every copy full at once, the
  newest particles up to the cap that the longest life has not ended, computed from the clock
  every frame, no runs kept. Its seed is of the place of the copy (a group placed again keeps
  the particles of a copy that did not move), and its births are late by a share of the step of
  its own: particle k of a copy is born at (k + phase) × step, so the copies of a forest do not
  emit in step. The draw distance passes a group whole by the sphere of its sources, then each
  copy; a copy is a record of the kind of its values, drawn with the emitters of the world.
- Everything else — scripts, lights, sounds, bodies, cameras — does not run on copies, and the
  editor names it under the World row of a terrain layer with the warning sign.

## 5. Not planned

- A simulation with state on the GPU (real collisions, forces that act during the flight): only
  when a game needs it. Miren has no compute shaders, and OpenGL 4.1 of macOS has none.
- A copy that turns into an entity near the player and back (to fell or to shake a tree): only
  when a game needs it.
- An asset of an effect; emitters on the CPU.
