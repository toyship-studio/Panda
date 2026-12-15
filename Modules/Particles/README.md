# Particles

Particle emitters for Panda, computed on the GPU. An entity with a `particleEmitterComponent`
emits particles: a rate, a lifetime, a cone around the entity's up axis, gravity, turbulence,
the size and the color over the life of a particle. A particle is a function of time computed
by the vertex shader (`panda/particles.hlsli` of the engine): the system keeps records of where
and when the particles were born, never the particles, so a particle costs the CPU nothing and
the emitters of one kind are one draw. Particles live in the world (the emitter can move and
leave a trail) or in the emitter's space.

A particle is a quad drawn with the material of the emitter. Without one it is the module's
particle material: unlit, its texture × the colors of the emitter, blended (a material of the
project on the template "Particle" gives the same look with a texture). Any material whose
shader computes particles will do: a particle shader of the project (`PandaSDK/docs/shaders.md`,
"Particle shaders") moves its particles its own way and gives them its own look, and a lit
template of the engine makes lit quads that cast shadows. `orientation` turns a particle facing
the camera (the default), along its flight, by a turn of its own that spins, or as the emitter
stands.

A script asks an emitter for a burst — a number of particles at once, whatever its rate: at the
entity or at a place of the world, with a tint over the colors of the emitter and a part of the
texture of its material per burst (`Bamboo::ParticleEmitterComponentAPI::emit` / `emitAt`). One
emitter with a rate of zero and an atlas in its material serves every puff and every chip of a
game; the bursts share the emitter's `maxParticles`. The particles do not collide, and the
blended ones are not sorted within a draw.

A particle may be a world instead of a quad (`world` of the emitter — any `.world` file: a
butterfly, a chip): the meshes of the world, with their materials, lit and casting shadows like
the meshes of the world around — no entity per particle, so a swarm of a hundred butterflies or
the chips of a broken crate cost a draw call per mesh of the world. Its sizes scale the world.
Only the look of the world is taken: its lights, scripts and colliders are not a part of a
particle (a script that needs whole copies places them with `WorldAPI::instantiate`).

`emitRadius` spreads the birth of particles over a volume around the emitter, `turbulence`
makes each of them wander on its own. `reach` (how far the particles go; reckoned from the
motion when 0) culls an emitter out of sight, `drawDistance` hides it far from the camera.

An emitter in a world that a system places many times without entities — the world of a tree
layer of a terrain — emits at every copy: leaves fall at every tree of a forest, each tree with
particles of its own, not born in step with the others, at the cost of the records of one kind.
A copy is a still emitter that has always played; there is nothing to burst it.

Engine part contributions: `particleEmitterComponent`, the world system `particles` (the records
of the emitters, a draw per kind: world particles and quads of an opaque material with the
opaque world and in the shadow passes, quads of a blended material after it), static resources
(the particle shader, its material, the quad mesh), the script table `particles`. The drawing
itself — the blocks, the includes, the particle variants of the engine's shaders — is the
core's (`Renderer3D::submitParticles`). Editor part: inspector section "Particle Emitter". SDK
part: `Bamboo/Components/ParticleEmitterComponentAPI.hpp`. The particles have a clock of their
own and run in the editor too, so emitters are visible while editing.
