#pragma once

#include "Panda/Assets/Base/AssetRef.hpp"
#include "Panda/Base/Base.hpp"

#include <glm/glm.hpp>

#include <cstdint>

namespace Panda {

// How a particle is turned (ParticleUbo::particleMode.z).
enum class ParticleOrientation : uint32_t {
    Velocity = 0, // it looks where it flies: its +Z along its velocity — a bird, an arrow
    Random = 1,   // a turn of its own from birth, spinning around an axis of its own — a leaf, a chip
    Emitter = 2,  // as the emitter stands — a lantern that rises upright
    Camera = 3,   // its +Z towards the camera — a spark, a puff of smoke
};

// Particle emitter: the settings are in the component (serialized into .world under the key
// particleEmitterComponent). A particle is computed on the GPU from the time (panda/particles.hlsli);
// the system keeps records of when and where the particles were born — never the particles.
struct ParticleEmitterComponent {
    bool playing = true;            // emission by the rate is running (live particles burn out in any case)
    float rate = 20.f;              // particles per second
    float lifetime = 2.f;           // particle lifetime, s
    float lifetimeVariation = 0.3f; // lifetime spread fraction (0..1)
    float speed = 2.f;              // initial speed along the emitter's +Y, m/s
    float speedVariation = 0.3f;    // speed spread fraction (0..1)
    float spreadDegrees = 25.f;     // half-angle of the spread cone around +Y
    glm::vec3 gravity{0.f, -1.f, 0.f}; // acceleration, m/s² (world or local — like the particles)
    float startSize = 0.25f;        // particle size at the start of life, m
    float endSize = 0.05f;          // and at the end
    Color startColor{1.f, 0.8f, 0.3f, 1.f};
    Color endColor{1.f, 0.2f, 0.05f, 0.f};
    uint32_t maxParticles = 500;    // the newest particles of the emission kept alive; and of a burst
    // What a quad particle is drawn with: a particle material, whose shader computes the particle
    // from its record (panda/particles.hlsli); empty — the module's default (the classic motion,
    // the colors of the emitter × the texture of the material).
    AssetRef<Asset> material;
    bool worldSpace = true;         // particles live in the world (a moving emitter leaves a trail)
    float emitRadius = 0.f;         // particles are born within this distance of the emitter, m (0 — at it)
    float turbulence = 0.f;         // a wandering push, each particle its own, m/s²
    // What a particle is: empty — a quad of the material; a world — the meshes of that world,
    // with their materials, lit and casting shadows like the meshes of the world it flies in (the
    // colors and the material of the emitter are not used then; the sizes are its scale).
    AssetRef<Asset> world;
    ParticleOrientation orientation = ParticleOrientation::Camera;
    float spinDegrees = 90.f;       // orientation Random: degrees per second
    // How far from the emitter its particles go, m: what is out of sight by it is not drawn; 0 —
    // reckoned from the motion (the speed, gravity, the turbulence over the longest life).
    float reach = 0.f;
    // Beyond this distance from the camera the emitter draws nothing, m; 0 — at any distance.
    float drawDistance = 0.f;
};

} // namespace Panda
