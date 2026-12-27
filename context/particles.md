# Particles

`Modules/Particles` has the component, the script table and the runs of emission; the core draws them
(`Renderer3D::submitParticles`, `panda/particles.hlsli`). The aim: an effect costs as little on thousands of
trees as on one. For users: `PandaSDK/docs/guide/particles.md`,
`PandaSDK/docs/reference/particle-shaders.md`.

## A particle is a function of time

- Its place, life, size and color are computed in the vertex shader from a record, its number and the clock.
  **The CPU keeps no particle.**
- A **record** is a run of particles born of one source. The particles of an emission are numbered by the
  clock, so its pieces never repeat one. A burst is a record of its own.
- A moving emitter leaves a piece of trail a frame. Past 256 pieces the two oldest become one.
- An emitter that appears playing is full at once, as if it had always gone on. One started later starts from
  now.
- The random values are hashes of the number and the seed. Channels 0–12 belong to the built-in motion, a
  shader of a project takes its own from 16.
- The clock belongs to the world and runs in the editor too.

## One draw per kind

- Emitters with the same values, material and world are one draw, 128 records at most.
- **There is no stream of instances.** The index of the instance gives the record and the slot. Miren draws
  from instance 0 (`Miren::setInstanceCount`).
- A particle is a quad, or a world whose meshes keep their materials. A mesh needs a shader with a particle
  variant (`panda/instance.hlsli`); one without is left out.
- Opaque ones are drawn with the world and cast shadows, blended ones after it.

## On copies of a world

An emitter in the world of a tree works at every tree: a still emission per copy, with a seed of its place and
births out of step with its neighbors, computed from the clock with no runs kept. The rule for what works on
copies: `instances.md`, "Copies that are not entities".

## An effect is the content of a project

The engine draws no falling leaves. What a project needs to make them is the measure of the mechanism: a
particle shader and a material whose parent is the crown material, an emitter in the world of the tree, and
`seasonShedding`, which says how fast the crown sheds now.

## Not planned

- State on the GPU: real collisions, forces in flight. Miren has no compute shaders, and neither has OpenGL on
  macOS.
- A copy that becomes an entity near the player.
- An asset of an effect; emitters on the CPU; sorting of blended particles inside a draw.
