#include "Panda/Particles/ParticleSystem.hpp"
#include "Panda/Particles/ParticleComponents.hpp"
#include "Panda/Particles/ParticlesResources.hpp"

#include <Foundation/Profile.hpp>
#include <Panda/GameLogic/Components/BaseComponents.hpp>
#include <Panda/GameLogic/Components/TransformComponent.hpp>
#include <Panda/GameLogic/Entity.hpp>
#include <Panda/GameLogic/Systems/RenderSystem.hpp>
#include <Panda/GameLogic/World.hpp>
#include <Panda/Renderer/InstancedModel.hpp>
#include <Panda/Renderer/Renderer3D.hpp>
#include <Panda/Renderer/RenderingMode.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <glm/gtc/constants.hpp>
#include <limits>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace Panda::Particles {

namespace {

    // The runs of the emission an emitter keeps at most: a moving emitter leaves one per frame of
    // its trail; past this the two oldest pieces of the trail become one (its bends get coarser).
    // The bursts are runs too, bounded by the cap of the particles.
    constexpr size_t MAX_RUNS = 256;
    // The beginning of an emission that has always gone on: an emitter that appears playing is full
    // at once.
    constexpr int64_t ALWAYS = std::numeric_limits<int64_t>::min() / 4;

    // Particles born from one source: one after another (the emission by the rate, a piece of the
    // trail of a moving emitter) or at once (a burst). A run of the emission numbers its particles
    // by the clock — particle k is born at k × step — so the pieces of one emission never repeat
    // a particle; a burst numbers its own from 0 under a seed of its own.
    struct Run {
        int64_t first = 0;  // its oldest particle that may live
        int64_t last = -1;  // its newest one (inclusive)
        double birth = 0.0; // a burst: when it was born
        double step = 0.0;  // the emission: 1 / rate; a burst: 0
        double phase = 0.0; // the emission of a copy: its births are late by this share of the step
        uint32_t seed = 0;
        bool growing = false;  // the emission goes on in it: the newest particle comes with the clock
        bool emission = false; // a part of the emission now: its newest particles count to the cap
        glm::vec3 from{0.f};   // the origin, in the space the particles live in
        float window = 0.f;    // a piece of the trail: the births between `from` and the source, s
        double windowEnd = 0.0;
        glm::mat4 source{1.f}; // the emitter at the end of the run (particles that live in the world)
        glm::vec4 tint{1.f};
        glm::vec4 rect{0.f, 0.f, 1.f, 1.f};

        // Born at once, not one after another by the clock.
        bool isBurst() const {
            return step <= 0.0;
        }
        // Born along the way of a moving emitter, between `from` and the source.
        bool isTrailPiece() const {
            return window > 0.f;
        }
        double birthOf(int64_t k) const {
            return isBurst() ? birth : (static_cast<double>(k) + phase) * step;
        }
    };

    // What the system keeps of an emitter between frames: its runs and where it stood.
    struct EmitterState {
        std::vector<Run> runs;
        uint32_t seed = 0;
        uint32_t bursts = 0;       // so far: the seed of the next one
        uint32_t emissions = 0;    // begun so far: the seed of the next one
        uint32_t emissionSeed = 0; // of the emission that goes on
        bool emitting = false;     // an emission goes on
        double step = 0.0;         // of the emission that goes on
        int64_t newest = 0;        // the newest particle of the emission (the cap counts back from it)
        bool seen = false;         // the system has had a frame of it
        bool worldSpace = true;    // where its runs live
        glm::mat4 lastModel{1.f};
        double lastTime = 0.0;
    };

    // Emitters drawn together — equal values, one material or one world — and their records of
    // this frame; each record with the sphere its particles stay within (culling per pass).
    struct Kind {
        ParticleUbo values;
        AssetRef<Asset> material; // a quad particle's
        AssetRef<Asset> world;    // a world particle's
        bool blended = false;     // quads of a blended material: drawn after the opaque world
        std::vector<ParticleRecord> records;
        std::vector<glm::vec4> spheres;
    };

    // The material the quads of a kind are drawn with: the one of its emitters, or the default of
    // the module.
    AssetRef<MaterialAsset> quadMaterialOf(const Kind &kind) {
        AssetRef<MaterialAsset> material = kind.material.as<MaterialAsset>();
        return material ? material : Resources::material;
    }

    // An emitter of a world a system placed copies of (ComponentCopies): the emitter as it was
    // then, and where it stands in each copy. A copy is a still emission that has always gone on
    // — it has no entity to start, stop or burst it — under a seed of its own, from where it
    // stands, and with births of its own, so that the copies do not emit in step.
    struct EmitterCopies {
        ParticleEmitterComponent emitter;
        std::vector<glm::mat4> sources;
        std::vector<uint32_t> seeds;
        glm::vec3 center{0.f}; // the sphere of the sources: a group beyond the draw distance is passed whole
        float radius = 0.f;
    };

    // Per-world system state (World::context): emitters by entity id, the copies of emitters by
    // the owner and the key of their groups, the clock of the particles, the kinds of the frame and
    // the models of the worlds particles are.
    struct ParticlesState {
        std::unordered_map<UUID, EmitterState> emitters;
        std::unordered_map<UUID, std::unordered_map<uint64_t, std::vector<EmitterCopies>>> copies;
        double clock = 0.0;
        double lastSteady = -1.0;
        std::vector<Kind> kinds;
        std::unordered_map<UUID, InstancedModel> models;
        // A pass: the records in its sight, by their counts.
        std::vector<uint32_t> inSight;
        std::vector<ParticleRecord> drawn;
    };

    uint32_t mix(uint32_t value) {
        value ^= value >> 16;
        value *= 0x7feb352du;
        value ^= value >> 15;
        value *= 0x846ca68bu;
        value ^= value >> 16;
        return value;
    }

    // The seed of an emitter: of its entity, never 0 (0 — not given yet).
    uint32_t seedOf(UUID id) {
        return mix(static_cast<uint32_t>(id)) | 1u;
    }

    double steadyNow() {
        using Clock = std::chrono::steady_clock;
        return std::chrono::duration<double>(Clock::now().time_since_epoch()).count();
    }

    float longestLife(const ParticleEmitterComponent &emitter) {
        return std::max(0.05f, emitter.lifetime * (1.f + glm::clamp(emitter.lifetimeVariation, 0.f, 1.f)));
    }

    uint32_t capOf(const ParticleEmitterComponent &emitter) {
        return std::max(1u, emitter.maxParticles);
    }

    bool sameMatrix(const glm::mat4 &a, const glm::mat4 &b) {
        for (int column = 0; column < 4; column++) {
            const glm::vec4 difference = glm::abs(a[column] - b[column]);
            if (std::max(std::max(difference.x, difference.y), std::max(difference.z, difference.w)) > 1.e-5f) {
                return false;
            }
        }
        return true;
    }

    // The origin of the emission: where the emitter stands, or the origin of its own space.
    glm::vec3 originOf(const EmitterState &state, const glm::mat4 &model) {
        return state.worldSpace ? glm::vec3(model[3]) : glm::vec3(0.f);
    }

    // A still run of the emission: it grows with the clock while the emitter stands.
    void beginStillRun(EmitterState &state, int64_t first, int64_t last, const glm::mat4 &model) {
        Run run;
        run.first = first;
        run.last = last;
        run.step = state.step;
        run.seed = state.emissionSeed;
        run.growing = true;
        run.emission = true;
        run.from = originOf(state, model);
        run.source = model;
        state.runs.push_back(run);
    }

    void beginEmission(EmitterState &state, double step, int64_t first, int64_t last, const glm::mat4 &model) {
        state.emitting = true;
        state.step = step;
        state.newest = last;
        state.emissionSeed = mix(state.seed ^ mix(++state.emissions));
        beginStillRun(state, first, last, model);
    }

    // The emission ends: what it gave burns out.
    void endEmission(EmitterState &state) {
        state.emitting = false;
        for (Run &run : state.runs) {
            run.growing = false;
            run.emission = false;
        }
    }

    // A new run of the emission past MAX_RUNS: the two oldest pieces of the trail become one, and
    // with none to merge the oldest run of the emission goes. The bursts are not counted here.
    void makeRoomForEmission(EmitterState &state) {
        size_t count = 0;
        for (const Run &run : state.runs) {
            if (!run.isBurst()) { count++; }
        }
        if (count < MAX_RUNS) { return; }
        size_t oldest = state.runs.size();
        size_t previous = state.runs.size();
        for (size_t i = 0; i < state.runs.size(); i++) {
            if (state.runs[i].isBurst()) { continue; }
            if (oldest == state.runs.size()) { oldest = i; }
            if (previous != state.runs.size()) {
                Run &older = state.runs[previous];
                const Run &newer = state.runs[i];
                if (older.isTrailPiece() && newer.isTrailPiece() && older.step == newer.step && older.seed == newer.seed &&
                    older.last + 1 == newer.first) {
                    const double windowBegin = older.windowEnd - older.window;
                    older.last = newer.last;
                    older.window = static_cast<float>(newer.windowEnd - windowBegin);
                    older.windowEnd = newer.windowEnd;
                    older.source = newer.source;
                    older.growing = newer.growing;
                    older.emission = older.emission || newer.emission;
                    state.runs.erase(state.runs.begin() + static_cast<std::ptrdiff_t>(i));
                    return;
                }
            }
            previous = i;
        }
        state.runs.erase(state.runs.begin() + static_cast<std::ptrdiff_t>(oldest));
    }

    // A frame of an emitter: the emission by the rate becomes runs (a still emitter grows one, a
    // moving one whose particles live in the world leaves a piece of trail per frame), the cap and
    // the lifetime cut the oldest, the burnt-out runs go.
    void
    advanceEmitter(EmitterState &state, const ParticleEmitterComponent &emitter, const glm::mat4 &model, double now) {
        const bool emits = emitter.playing && emitter.rate > 0.f;
        const double step = emits ? 1.0 / static_cast<double>(emitter.rate) : 0.0;
        const auto newestAt = [step](double time) { return static_cast<int64_t>(std::floor(time / step)); };
        if (state.seen && state.worldSpace != emitter.worldSpace) {
            // The particles move to the other space: they begin anew there.
            state.runs.clear();
            state.emitting = false;
            state.seen = false;
        }
        state.worldSpace = emitter.worldSpace;
        if (!state.seen) {
            // An emitter that appears playing has always played: it is full at once.
            state.seen = true;
            if (emits) { beginEmission(state, step, ALWAYS, newestAt(now), model); }
        } else if (state.emitting && (!emits || step != state.step)) {
            endEmission(state);
            // Another rate is another emission, from now on.
            if (emits) { beginEmission(state, step, newestAt(now) + 1, newestAt(now), model); }
        } else if (!state.emitting && emits) {
            beginEmission(state, step, newestAt(now) + 1, newestAt(now), model);
        } else if (state.emitting) {
            const int64_t before = state.newest;
            const int64_t newest = newestAt(now);
            state.newest = newest;
            Run *growing = nullptr;
            for (Run &run : state.runs) {
                if (run.growing) { growing = &run; }
            }
            if (emitter.worldSpace && !sameMatrix(model, state.lastModel)) {
                // It moved: the particles born since the last frame go from where it stood to
                // where it stands — a piece of the trail; the still run before it is done.
                if (growing != nullptr) { growing->growing = false; }
                if (newest > before) {
                    makeRoomForEmission(state);
                    Run piece;
                    piece.first = before + 1;
                    piece.last = newest;
                    piece.step = step;
                    piece.seed = state.emissionSeed;
                    piece.emission = true;
                    piece.from = glm::vec3(state.lastModel[3]);
                    piece.window = static_cast<float>(now - state.lastTime);
                    piece.windowEnd = now;
                    piece.source = model;
                    state.runs.push_back(piece);
                }
            } else if (growing != nullptr) {
                growing->last = newest;
                growing->source = model;
                growing->from = originOf(state, model);
            } else {
                // It stopped: a still run again.
                makeRoomForEmission(state);
                beginStillRun(state, before + 1, newest, model);
            }
        }
        state.lastModel = model;
        state.lastTime = now;

        // The cap keeps the newest particles of the emission; a particle older than the longest
        // life is gone. Neither comes back, whatever the values do later.
        const double life = longestLife(emitter);
        const int64_t capFirst = state.newest - static_cast<int64_t>(capOf(emitter)) + 1;
        for (Run &run : state.runs) {
            if (run.emission) { run.first = std::max(run.first, capFirst); }
            if (!run.isBurst()) {
                run.first = std::max(run.first, static_cast<int64_t>(std::ceil((now - life) / run.step)));
            }
        }
        state.runs.erase(
            std::remove_if(
                state.runs.begin(),
                state.runs.end(),
                [&](const Run &run) {
                    if (run.growing) { return false; }
                    return run.first > run.last || now - run.birthOf(run.last) >= life;
                }
            ),
            state.runs.end()
        );
    }

    // The values of the emitter the shader reads: the emitters with equal ones are drawn together.
    ParticleUbo valuesOf(const ParticleEmitterComponent &emitter, bool isWorld) {
        ParticleUbo values;
        values.particleLife = glm::vec4(
            emitter.lifetime,
            glm::clamp(emitter.lifetimeVariation, 0.f, 1.f),
            emitter.speed,
            glm::clamp(emitter.speedVariation, 0.f, 1.f)
        );
        values.particleShape = glm::vec4(
            std::cos(glm::radians(glm::clamp(emitter.spreadDegrees, 0.f, 180.f))),
            std::max(0.f, emitter.emitRadius),
            std::max(0.f, emitter.turbulence),
            glm::radians(emitter.spinDegrees)
        );
        values.particleGravity = glm::vec4(emitter.gravity, 0.f);
        values.particleSize = glm::vec4(emitter.startSize, emitter.endSize, 0.f, 0.f);
        if (!isWorld) {
            // The meshes of a world keep their materials: the colors are not theirs.
            const Color &start = emitter.startColor;
            const Color &end = emitter.endColor;
            values.particleStartColor = glm::vec4(start.r, start.g, start.b, start.a);
            values.particleEndColor = glm::vec4(end.r, end.g, end.b, end.a);
        }
        values.particleMode =
            glm::uvec4(0u, emitter.worldSpace ? 1u : 0u, static_cast<uint32_t>(emitter.orientation), 0u);
        return values;
    }

    // How far from its origin a particle of the emitter can go over the longest life.
    float reachOf(const ParticleEmitterComponent &emitter) {
        if (emitter.reach > 0.f) { return emitter.reach; }
        const float life = longestLife(emitter);
        const float speed = std::abs(emitter.speed) * (1.f + glm::clamp(emitter.speedVariation, 0.f, 1.f));
        // The turbulence: the displacement of its two waves, bounded per axis (panda/particles.hlsli).
        const float turbulence = 0.5f * std::max(0.f, emitter.turbulence) *
                                 (life / 1.1f + 2.f / (1.1f * 1.1f) + life / 2.9f + 2.f / (2.9f * 2.9f)) * 1.7321f;
        return speed * life + 0.5f * glm::length(emitter.gravity) * life * life + turbulence +
               std::max(0.f, emitter.emitRadius);
    }

    float largestScale(const glm::mat4 &model) {
        return std::max(
            std::max(glm::length(glm::vec3(model[0])), glm::length(glm::vec3(model[1]))),
            glm::length(glm::vec3(model[2]))
        );
    }

    Kind &kindOf(
        ParticlesState &state, const ParticleUbo &values, const AssetRef<Asset> &material, const AssetRef<Asset> &world
    ) {
        for (Kind &kind : state.kinds) {
            if (kind.material.getId() == material.getId() && kind.world.getId() == world.getId() &&
                std::memcmp(&kind.values, &values, sizeof(ParticleUbo)) == 0) {
                return kind;
            }
        }
        Kind &kind = state.kinds.emplace_back();
        kind.values = values;
        kind.material = material;
        kind.world = world;
        return kind;
    }

    // The model of a world a particle is, kept while its source is the same.
    const InstancedModel &modelOf(ParticlesState &state, const AssetRef<Asset> &world) {
        InstancedModel &model = state.models[world.getId()];
        if (model.stamp() != InstancedModel::stampOfWorld(world)) { model = InstancedModel::ofWorld(world); }
        return model;
    }

    // How far a drawn particle of the emitter reaches from where it is: the half diagonal of a
    // quad, the extent of a world from its root at the larger size. False — the world of the
    // particle draws nothing (yet).
    bool extentOf(ParticlesState &state, const ParticleEmitterComponent &emitter, float &outExtent) {
        outExtent = std::max(std::abs(emitter.startSize), std::abs(emitter.endSize));
        if (emitter.world.getId() == 0) {
            outExtent *= 0.7072f;
            return true;
        }
        const InstancedModel &particle = modelOf(state, emitter.world);
        if (particle.empty()) { return false; }
        glm::vec3 boundsMin, boundsMax;
        if (particle.bounds(boundsMin, boundsMax)) { outExtent *= glm::max(glm::length(boundsMin), glm::length(boundsMax)); }
        return true;
    }

    Kind &kindOf(ParticlesState &state, const ParticleEmitterComponent &emitter) {
        const bool isWorld = emitter.world.getId() != 0;
        return kindOf(
            state,
            valuesOf(emitter, isWorld),
            isWorld ? AssetRef<Asset>() : emitter.material,
            isWorld ? emitter.world : AssetRef<Asset>()
        );
    }

    // A run of an emitter that stands at `model` as a record of its kind, with the sphere its
    // particles stay in (`reach` around their origin).
    void recordRun(Kind &kind, const Run &run, bool worldSpace, const glm::mat4 &model, double now, uint32_t cap, float reach) {
        if (run.first > run.last) { return; }
        const int64_t count = std::min<int64_t>(run.last - run.first + 1, cap);
        const int64_t first = run.last - count + 1;
        const glm::mat4 &source = worldSpace ? run.source : model;
        ParticleRecord record;
        for (int row = 0; row < 3; row++) {
            record.source[row] = glm::vec4(source[0][row], source[1][row], source[2][row], source[3][row]);
        }
        record.from = glm::vec4(run.from, run.window);
        record.time = glm::vec4(
            static_cast<float>(now - run.birthOf(first)),
            static_cast<float>(run.step),
            0.f,
            static_cast<float>(now - run.windowEnd)
        );
        record.index = glm::uvec4(static_cast<uint32_t>(first), run.seed, static_cast<uint32_t>(count), 0u);
        record.tint = run.tint;
        record.rect = run.rect;
        // Where its particles are: around the origin — the middle of a piece of the trail.
        glm::vec3 center = worldSpace ? run.from : glm::vec3(model * glm::vec4(run.from, 1.f));
        float radius = reach;
        if (run.isTrailPiece()) {
            const glm::vec3 end(source[3]);
            radius += glm::length(end - center) * 0.5f;
            center = (center + end) * 0.5f;
        }
        kind.records.push_back(record);
        kind.spheres.emplace_back(center, radius);
    }

    // The runs of the emitter as records of its kind.
    void recordEmitter(
        Kind &kind,
        const EmitterState &state,
        const ParticleEmitterComponent &emitter,
        const glm::mat4 &model,
        double now,
        float extent
    ) {
        const uint32_t cap = capOf(emitter);
        const float scale = emitter.worldSpace ? 1.f : largestScale(model);
        const float reach = reachOf(emitter) * scale + extent;
        for (const Run &run : state.runs) {
            recordRun(kind, run, emitter.worldSpace, model, now, cap, reach);
        }
    }

    // The copies of an emitter in sight of the draw distance as records: each the run its
    // emission has now — the newest particles up to the cap that the longest life has not ended.
    void recordCopies(ParticlesState &state, const EmitterCopies &copies, const glm::vec3 &cameraPosition, double now) {
        const ParticleEmitterComponent &emitter = copies.emitter;
        const float drawDistance = emitter.drawDistance;
        if (drawDistance > 0.f && glm::distance(copies.center, cameraPosition) - copies.radius > drawDistance) { return; }
        float extent;
        if (!extentOf(state, emitter, extent)) { return; }
        Kind &kind = kindOf(state, emitter);
        const double step = 1.0 / static_cast<double>(emitter.rate);
        const double life = longestLife(emitter);
        const uint32_t cap = capOf(emitter);
        const float reach = reachOf(emitter);
        for (size_t i = 0; i < copies.sources.size(); i++) {
            const glm::mat4 &source = copies.sources[i];
            if (drawDistance > 0.f && glm::distance(glm::vec3(source[3]), cameraPosition) > drawDistance) { continue; }
            Run run;
            run.step = step;
            run.seed = copies.seeds[i];
            run.phase = static_cast<double>(run.seed >> 8) * (1.0 / 16777216.0);
            run.last = static_cast<int64_t>(std::floor(now / step - run.phase));
            run.first = std::max(run.last - static_cast<int64_t>(cap) + 1, static_cast<int64_t>(std::ceil((now - life) / step - run.phase)));
            run.from = emitter.worldSpace ? glm::vec3(source[3]) : glm::vec3(0.f);
            run.source = source;
            const float scale = emitter.worldSpace ? 1.f : largestScale(source);
            recordRun(kind, run, emitter.worldSpace, source, now, cap, reach * scale + extent);
        }
    }

    // A frame of the particles: every emitter moves its runs once — in the scene pass, the first
    // traversal of a frame — and they are gathered into kinds as records. The clock is the system's
    // own: the particles live the same way in the editor (it does not simulate the world) and in
    // the game.
    void advance(World &world, const glm::vec3 &cameraPosition) {
        ParticlesState &state = world.context<ParticlesState>();
        const double steady = steadyNow();
        state.clock += state.lastSteady < 0.0 ? 0.0 : std::min(steady - state.lastSteady, 0.1);
        state.lastSteady = steady;
        const double now = state.clock;
        for (Kind &kind : state.kinds) {
            kind.records.clear();
            kind.spheres.clear();
        }

        std::unordered_set<UUID> alive;
        auto view = world.getAllEntitiesWith<IdComponent, ParticleEmitterComponent, TransformComponent>();
        for (auto entityHandle : view) {
            if (!world.isValidEntt(entityHandle)) { continue; }
            const UUID id = view.get<IdComponent>(entityHandle).id;
            const ParticleEmitterComponent &emitter = view.get<ParticleEmitterComponent>(entityHandle);
            const glm::mat4 model = world.getWorldSpaceTransformMatrix(world.entity(entityHandle));
            EmitterState &emitterState = state.emitters[id];
            if (emitterState.seed == 0) { emitterState.seed = seedOf(id); }
            alive.insert(id);
            advanceEmitter(emitterState, emitter, model, now);
            if (emitterState.runs.empty()) { continue; }
            if (emitter.drawDistance > 0.f &&
                glm::distance(glm::vec3(model[3]), cameraPosition) > emitter.drawDistance) {
                continue;
            }
            float extent;
            if (!extentOf(state, emitter, extent)) { continue; }
            recordEmitter(kindOf(state, emitter), emitterState, emitter, model, now, extent);
        }
        for (const auto &[owner, groups] : state.copies) {
            for (const auto &[key, emitters] : groups) {
                for (const EmitterCopies &copies : emitters) {
                    recordCopies(state, copies, cameraPosition, now);
                }
            }
        }
        // Emitters that left the world (deleted, component removed) — their state is dropped.
        for (auto it = state.emitters.begin(); it != state.emitters.end();) {
            it = alive.count(it->first) ? std::next(it) : state.emitters.erase(it);
        }
        // Kinds no emitter has any more, and the models of worlds no kind is.
        state.kinds.erase(
            std::remove_if(
                state.kinds.begin(), state.kinds.end(), [](const Kind &kind) { return kind.records.empty(); }
            ),
            state.kinds.end()
        );
        for (auto it = state.models.begin(); it != state.models.end();) {
            const bool used = std::any_of(state.kinds.begin(), state.kinds.end(), [&it](const Kind &kind) {
                return kind.world.getId() == it->first;
            });
            it = used ? std::next(it) : state.models.erase(it);
        }
        // A quad of a blended material goes after the opaque world (the material may change).
        for (Kind &kind : state.kinds) {
            if (kind.world.getId() != 0) { continue; }
            AssetRef<MaterialAsset> material = quadMaterialOf(kind);
            kind.blended = material && material->isBlended();
        }
    }

    // The records of the kind in sight of the pass, drawn in draws of similar counts: the slots of a
    // draw are the largest count in it, so a record of few particles does not share a draw with
    // one of many.
    template<typename Submit>
    void drawKind(ParticlesState &state, const Kind &kind, const RenderSystem::Frustum &frustum, Submit &&submit) {
        std::vector<uint32_t> &inSight = state.inSight;
        inSight.clear();
        for (uint32_t i = 0; i < kind.records.size(); i++) {
            const glm::vec4 &sphere = kind.spheres[i];
            const glm::vec3 center(sphere);
            if (frustum.visible(glm::mat4(1.f), center - glm::vec3(sphere.w), center + glm::vec3(sphere.w))) {
                inSight.push_back(i);
            }
        }
        std::sort(inSight.begin(), inSight.end(), [&kind](uint32_t a, uint32_t b) {
            return kind.records[a].index.z > kind.records[b].index.z;
        });
        std::vector<ParticleRecord> &drawn = state.drawn;
        size_t begin = 0;
        while (begin < inSight.size()) {
            const uint32_t slots = kind.records[inSight[begin]].index.z;
            size_t end = begin + 1;
            while (end < inSight.size() && kind.records[inSight[end]].index.z * 2 > slots) {
                end++;
            }
            drawn.clear();
            for (size_t i = begin; i < end; i++) {
                drawn.push_back(kind.records[inSight[i]]);
            }
            ParticleUbo values = kind.values;
            values.particleMode.x = slots;
            submit(values, drawn.data(), static_cast<uint32_t>(drawn.size()));
            begin = end;
        }
    }

    // The quads of a kind in sight of the pass, with its material.
    void drawQuads(ParticlesState &state, const Kind &kind, const RenderSystem::Frustum &frustum, Renderer3D &renderer) {
        if (!Resources::quadMesh) { return; }
        AssetRef<MaterialAsset> material = quadMaterialOf(kind);
        drawKind(state, kind, frustum, [&](const ParticleUbo &values, const ParticleRecord *records, uint32_t count) {
            renderer.submitParticles(*Resources::quadMesh, material, values, records, count);
        });
    }

    // The particles that are worlds, and the quads of an opaque material: with the opaque world —
    // lit, in the depth of the scene, casting shadows.
    void submit(World &world, Renderer3D &renderer, const glm::vec3 &cameraPosition, const glm::mat4 &viewProj) {
        const RenderingMode mode = renderer.getMode();
        if (mode != RenderingMode::DEFAULT && mode != RenderingMode::SHADOW_DEPTH) { return; } // not picked
        PANDA_PROFILE_SCOPE_N("World: particles");
        if (mode == RenderingMode::DEFAULT) { advance(world, cameraPosition); }
        ParticlesState &state = world.context<ParticlesState>();
        const RenderSystem::Frustum frustum = RenderSystem::Frustum::of(viewProj);
        for (const Kind &kind : state.kinds) {
            if (kind.world.getId() == 0) {
                if (!kind.blended) { drawQuads(state, kind, frustum, renderer); }
                continue;
            }
            const InstancedModel &model = modelOf(state, kind.world);
            drawKind(state, kind, frustum, [&](ParticleUbo values, const ParticleRecord *records, uint32_t count) {
                for (const InstancedModel::Part &part : model.parts()) {
                    values.particlePlace = model.places()[part.place];
                    renderer.submitParticles(part, values, records, count);
                }
            });
        }
    }

    // The quads of a blended material: over the finished scene.
    void submitBlended(World &world, Renderer3D &renderer, const glm::vec3 &, const glm::mat4 &viewProj) {
        if (renderer.getMode() != RenderingMode::DEFAULT) { return; } // neither shadows nor picking
        PANDA_PROFILE_SCOPE_N("World: particle quads");
        ParticlesState &state = world.context<ParticlesState>();
        const RenderSystem::Frustum frustum = RenderSystem::Frustum::of(viewProj);
        for (const Kind &kind : state.kinds) {
            if (kind.world.getId() == 0 && kind.blended) { drawQuads(state, kind, frustum, renderer); }
        }
    }

} // namespace

uint32_t emit(
    World &world, Entity entity, uint32_t count, const glm::vec3 *position, const glm::vec4 &tint, const glm::vec4 &rect
) {
    if (!entity.isValid() || !entity.hasComponent<ParticleEmitterComponent>() || count == 0) { return 0; }
    const ParticleEmitterComponent &emitter = entity.getComponent<ParticleEmitterComponent>();
    ParticlesState &state = world.context<ParticlesState>();
    EmitterState &emitterState = state.emitters[entity.getId()];
    if (emitterState.seed == 0) { emitterState.seed = seedOf(entity.getId()); }
    // The bursts share the cap of the emitter: the particles of those still alive count.
    const double now = state.clock;
    const double life = longestLife(emitter);
    uint32_t living = 0;
    for (const Run &run : emitterState.runs) {
        if (run.isBurst() && now - run.birth < life) { living += static_cast<uint32_t>(run.last - run.first + 1); }
    }
    const uint32_t cap = capOf(emitter);
    if (living >= cap) { return 0; }
    const uint32_t emitted = std::min(count, cap - living);
    const glm::mat4 model = world.getWorldSpaceTransformMatrix(entity);
    Run burst;
    burst.first = 0;
    burst.last = static_cast<int64_t>(emitted) - 1;
    burst.birth = now;
    burst.seed = mix(emitterState.seed ^ mix(0x80000000u | ++emitterState.bursts));
    // The particles of a local emitter live in its space: a place of the world is brought there.
    if (emitter.worldSpace) {
        burst.from = position != nullptr ? *position : glm::vec3(model[3]);
    } else {
        burst.from = position != nullptr ? glm::vec3(glm::inverse(model) * glm::vec4(*position, 1.f)) : glm::vec3(0.f);
    }
    burst.source = model;
    burst.tint = tint;
    burst.rect = rect;
    emitterState.runs.push_back(burst);
    return emitted;
}

void placeCopies(World &world, const CopyGroup &group) {
    if (group.count == 0 || !group.part.isValid() || !group.part.hasComponent<ParticleEmitterComponent>()) { return; }
    const ParticleEmitterComponent &emitter = group.part.getComponent<ParticleEmitterComponent>();
    if (!emitter.playing || emitter.rate <= 0.f) { return; }
    EmitterCopies copies;
    copies.emitter = emitter;
    copies.sources.reserve(group.count);
    copies.seeds.reserve(group.count);
    // The seed of a copy is of where it stands: a group placed again keeps the particles of a
    // copy that did not move.
    const uint32_t partSeed = seedOf(group.part.getId());
    glm::vec3 low(std::numeric_limits<float>::max());
    glm::vec3 high(std::numeric_limits<float>::lowest());
    for (uint32_t i = 0; i < group.count; i++) {
        const Pose pose = group.copies[i] * group.partPose;
        copies.sources.push_back(pose.matrix());
        const glm::uvec3 bits = glm::floatBitsToUint(pose.position);
        copies.seeds.push_back(mix(partSeed ^ mix(bits.x ^ mix(bits.y ^ mix(bits.z)))) | 1u);
        low = glm::min(low, pose.position);
        high = glm::max(high, pose.position);
    }
    copies.center = (low + high) * 0.5f;
    copies.radius = glm::length(high - low) * 0.5f;
    world.context<ParticlesState>().copies[group.owner][group.key].push_back(std::move(copies));
}

void clearCopies(World &world, UUID owner, uint64_t key) {
    ParticlesState *state = world.findContext<ParticlesState>();
    if (state == nullptr) { return; }
    const auto found = state->copies.find(owner);
    if (found == state->copies.end()) { return; }
    if (key != CopyGroup::EVERY_GROUP) {
        found->second.erase(key);
        if (!found->second.empty()) { return; }
    }
    state->copies.erase(found);
}

WorldSystem worldSystem() {
    WorldSystem system;
    system.name = "particles";
    // The particles that are worlds and the opaque quads are drawn with the world; the blended
    // quads go after the opaque world.
    system.submit = submit;
    system.submitBlended = submitBlended;
    return system;
}

} // namespace Panda::Particles
