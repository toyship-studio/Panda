#include "Panda/Particles/ParticlesExtensions.hpp"
#include "Panda/Particles/ParticleComponents.hpp"
#include "Panda/Particles/ParticleDtos.hpp"
#include "Panda/Particles/ParticleSystem.hpp"
#include "Panda/Particles/ParticlesResources.hpp"

#include <Panda/Extensions/Extensions.hpp>
#include <Panda/GameLogic/Entity.hpp>

namespace Panda::Particles {

namespace {

    void encodeEmitter(Rain::Encoder &encoder, Entity entity) {
        const ParticleEmitterComponent &emitter = entity.getComponent<ParticleEmitterComponent>();
        ParticleEmitterDto dto;
        dto.playing = emitter.playing;
        dto.rate = emitter.rate;
        dto.lifetime = emitter.lifetime;
        dto.lifetimeVariation = emitter.lifetimeVariation;
        dto.speed = emitter.speed;
        dto.speedVariation = emitter.speedVariation;
        dto.spreadDegrees = emitter.spreadDegrees;
        dto.gravity = emitter.gravity;
        dto.startSize = emitter.startSize;
        dto.endSize = emitter.endSize;
        dto.startColor = emitter.startColor;
        dto.endColor = emitter.endColor;
        dto.maxParticles = emitter.maxParticles;
        dto.material = emitter.material.getId();
        dto.worldSpace = emitter.worldSpace;
        dto.emitRadius = emitter.emitRadius;
        dto.turbulence = emitter.turbulence;
        dto.world = emitter.world.getId();
        dto.orientation = static_cast<uint32_t>(emitter.orientation);
        dto.spinDegrees = emitter.spinDegrees;
        dto.reach = emitter.reach;
        dto.drawDistance = emitter.drawDistance;
        encoder.encode("particleEmitterComponent", dto);
    }

    void decodeEmitter(Rain::Decoder &decoder, Entity entity) {
        ParticleEmitterDto dto;
        if (!decoder.decode("particleEmitterComponent", dto)) { return; }
        ParticleEmitterComponent &emitter = entity.addComponent<ParticleEmitterComponent>();
        emitter.playing = dto.playing;
        emitter.rate = dto.rate;
        emitter.lifetime = dto.lifetime;
        emitter.lifetimeVariation = dto.lifetimeVariation;
        emitter.speed = dto.speed;
        emitter.speedVariation = dto.speedVariation;
        emitter.spreadDegrees = dto.spreadDegrees;
        emitter.gravity = dto.gravity;
        emitter.startSize = dto.startSize;
        emitter.endSize = dto.endSize;
        emitter.startColor = dto.startColor;
        emitter.endColor = dto.endColor;
        emitter.maxParticles = dto.maxParticles;
        emitter.material = AssetRef<Asset>(dto.material);
        emitter.worldSpace = dto.worldSpace;
        emitter.emitRadius = dto.emitRadius;
        emitter.turbulence = dto.turbulence;
        emitter.world = AssetRef<Asset>(dto.world);
        emitter.orientation = dto.orientation <= static_cast<uint32_t>(ParticleOrientation::Camera)
                                  ? static_cast<ParticleOrientation>(dto.orientation)
                                  : ParticleOrientation::Camera;
        emitter.spinDegrees = dto.spinDegrees;
        emitter.reach = dto.reach;
        emitter.drawDistance = dto.drawDistance;
    }

} // namespace

void registerExtensions(Extensions &extensions) {
    ComponentType emitter =
        componentType<ParticleEmitterComponent>("particleEmitterComponent", encodeEmitter, decodeEmitter);
    // The copies of a world (the trees of a terrain layer) emit as the emitter of the world does.
    emitter.copies.place = placeCopies;
    emitter.copies.clear = clearCopies;
    extensions.components.add(std::move(emitter));
    extensions.worldSystems.add(worldSystem());
    extensions.resourceProviders.add(Resources::provider());
    extensions.scriptHostApis.add(scriptHostApiTable());
}

} // namespace Panda::Particles
