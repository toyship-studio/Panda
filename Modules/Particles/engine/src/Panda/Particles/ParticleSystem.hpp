#pragma once

#include "Panda/Extensions/ComponentTypes.hpp"
#include "Panda/Extensions/ScriptHostApis.hpp"
#include "Panda/Extensions/WorldSystems.hpp"

#include <glm/glm.hpp>

#include <cstdint>

namespace Panda {

class Entity;
class World;

namespace Particles {

    // World system of the particles. A particle is computed on the GPU from the time
    // (panda/particles.hlsli): the system keeps runs of births per emitter — the emission of a
    // still emitter, a piece of the trail per frame of a moving one, a burst — and gives them to
    // Renderer3D::submitParticles as records, emitters with equal values in one draw (a kind). The
    // quads of a blended material are drawn after the opaque world; the meshes of a world particle
    // and the quads of an opaque material with it, casting shadows. It takes time from its own
    // clock, not from World::update — particles live the same way both in the editor (EDIT does
    // not simulate the world) and in the game.
    WorldSystem worldSystem();

    // Particles of an emitter at once, whatever its rate and whether it plays: a puff, a splash,
    // the chips of what broke. `position` is in the world (null — at the emitter); the colors of
    // the emitter are multiplied by `tint`; a particle shows the part `rect` of the texture of its
    // material (x, y, width, height in shares of it, from its upper left corner). The bursts of an
    // emitter share its cap: the answer is how many were emitted.
    uint32_t emit(
        World &world, Entity entity, uint32_t count, const glm::vec3 *position, const glm::vec4 &tint, const glm::vec4 &rect
    );

    // The copies of an emitter of a world that a system places without entities (ComponentCopies
    // of particleEmitterComponent — the trees of a terrain layer): each copy is a still emission
    // of the emitter as it is when the group is placed, that has always gone on, of a seed and of
    // births of its own. A copy has nothing to start, stop or burst it: an emitter that does not
    // play gives its copies nothing.
    void placeCopies(World &world, const CopyGroup &group);
    void clearCopies(World &world, UUID owner, uint64_t key);

    // The "particles" table of the scripts (ParticlesScriptApi.hpp).
    ScriptHostApiTable scriptHostApiTable();

} // namespace Particles

} // namespace Panda
