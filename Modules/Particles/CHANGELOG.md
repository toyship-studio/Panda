# Changelog

## Unreleased

- A particle that is a model is a world: `world` of the emitter, any `.world` file (it was
  `prefab`; the engine has no `.prefab` files any more — a world is placed in a world). An
  emitter written with `prefab` draws quads until a world is chosen for it.
- The emitter runs on the GPU. A particle is a function of time computed by the vertex shader
  (`panda/particles.hlsli`); the system keeps runs of births as records, never the particles,
  and does no work per particle. The emitters of equal values and one material or world are drawn
  together, a draw per kind and 128 records; each record is culled by the sphere its particles
  stay in.
- `material` replaces `texture`: a quad is drawn with a material whose shader computes
  particles — the module's (unlit, its texture × the colors of the emitter), a particle shader of
  the project, or a lit template of the engine (lit quads that cast shadows). Quads of an opaque
  or masked material are drawn with the opaque world; blended ones after it. An emitter written
  with `texture` draws plain quads of the module's material until a material is chosen (a
  material on the template "Particle" with that texture is the old look).
- `orientation` applies to quads too; facing the camera (3) is the default.
- `maxParticles` keeps the newest particles of the emission; the bursts share it and have no
  other bound.
- An emitter that appears playing is full at once; switching `worldSpace` begins its particles
  anew.
- `reach` (how far the particles go, for culling; 0 — reckoned from the motion) and
  `drawDistance` (nothing beyond it from the camera).
- An emitter in a world a system places without entities — the world of a tree layer of a
  terrain — emits at every copy: each copy is a still emission that has always gone on, under a
  seed of its own place and with births of its own phase, so the copies are not in step. The
  copies are records of the kinds of the emitters, culled by the draw distance per group and
  per copy. A copy has nothing to start, stop or burst it: an emitter that does not play gives
  its copies nothing.

## 0.3.0

- A particle may be a prefab (`prefab` of the emitter): every particle is drawn as the meshes of
  the prefab, each where it stands under the root, with their materials — lit, in the depth of
  the scene, casting shadows — as instances, one draw call per mesh whatever the number of
  particles (`Panda/Renderer/InstancedModel`). No entity is made for a particle: what else the
  prefab holds (lights, scripts, colliders) is not a part of it. `orientation` says how such a
  particle is turned — along its velocity, a turn of its own that spins (`spinDegrees`), or as
  the emitter stands; its sizes are the scale of the prefab. The colors, the texture and the
  tint of a burst belong to the quads and are not used.
- `emitRadius`: particles are born anywhere within the distance of the emitter (a meadow, a
  crown, a cloud) instead of at its point. `turbulence`: a wandering push, each particle its
  own — smoke that curls, a leaf that flutters, a swarm.
- The system moves the particles once a frame, in the scene pass of the opaque world
  (`WorldSystem::submit`); the quads are still submitted after it.

## 0.2.0

- Bursts: a number of particles at once, whatever the rate of the emitter — at a place of the
  world, tinted, each showing a part of the emitter's texture (a cell of a sheet, a bit of an
  atlas). A particle carries its tint and its texture part to the instance stream.
- The quads are submitted after the opaque world (`WorldSystem::submitBlended`): drawn before it,
  they were painted over by everything behind them — seen only against the sky.
- The script API: the table `particles` and `Bamboo::ParticleEmitterComponentAPI` (`setPlaying`,
  `isPlaying`, `emit`, `emitAt`) — the SDK part of the module.

## 0.1.0

- Emitter component, CPU simulation, instanced camera-facing quads with color and size over life.
