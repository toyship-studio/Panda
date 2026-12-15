# Particles: the SDK part

The scripting API of the module, compiled into `PandaSDK` and shipped as `include/Bamboo/…` of
the SDK package; it talks to the engine through the `particles` table
(`Panda/Particles/ParticlesScriptApi.hpp`) and does nothing in a game without the module.

- `Bamboo/Components/ParticleEmitterComponentAPI.hpp` — the particle emitter of an entity:
  `setPlaying` / `isPlaying` (the emission by the rate), `emit` (a burst at the entity) and
  `emitAt` (a burst at a place of the world, with a tint over the emitter's colors and a part of
  the texture of its material). The rate, the lifetime, the cone, the sizes, the colors, the
  material and the world a particle is are the component's, set in the inspector (the tint and
  the texture part of a burst speak of quads: an emitter of a world takes the count and the
  place); a script reaches an emitter through the entity that carries it (an `EntityHandle`
  field, or a name).
