// PANDA_PARTICLE, PANDA_PARTICLE_RECORDS — the particles of an emitter. A particle is a function of
// time, computed here: the CPU keeps records of where and when particles were born (a stream while
// the emitter plays, a burst, a piece of the trail of a moving emitter), never the particles. The
// instances of a particle draw have no stream: the index of the instance (an input with the
// semantic PANDA_PARTICLE_ID) names the record and the slot in it (Panda::ParticleUbo,
// Panda::ParticleRecord). The blocks are generated from those structs.
//
// particleOf gives the classic motion of the engine's emitter: a cone around the +Y of the source,
// gravity, turbulence, the size and the color over the life, the turn. A particle shader of a
// project may use it, or read the record and the random values of a particle and move it its own
// way. The random values are hashes of the particle: the same records give the same particles.
#include "panda/blocks/particle.hlsli"
#include "panda/blocks/particle_records.hlsli"
#include "panda/view.hlsli"

// The index of the instance, from 0 in every draw (Miren draws no base instance): SV_InstanceID
// where the HLSL is compiled as it is (D3D11); through Slang the instance index of SPIR-V as it
// is — Slang's SV_InstanceID subtracts the base instance, which OpenGL ES cannot read.
#ifdef __SLANG__
#define PANDA_PARTICLE_ID SV_VulkanInstanceID
#else
#define PANDA_PARTICLE_ID SV_InstanceID
#endif

struct ParticleRecord {
    float4 source0; // the rows of the affine matrix world ← source
    float4 source1;
    float4 source2;
    float4 from;    // xyz — the origin, w — the window of births (s)
    float4 time;    // x — the age of the first particle, y — the time between births, w — the age of the window's end
    uint4 index;    // x — the first particle, y — the seed, z — the count
    float4 tint;
    float4 rect;
};

ParticleRecord particleRecord(uint record) {
    const uint base = record * 8u;
    ParticleRecord result;
    result.source0 = particleRecords[base];
    result.source1 = particleRecords[base + 1u];
    result.source2 = particleRecords[base + 2u];
    result.from = particleRecords[base + 3u];
    result.time = particleRecords[base + 4u];
    result.index = asuint(particleRecords[base + 5u]);
    result.tint = particleRecords[base + 6u];
    result.rect = particleRecords[base + 7u];
    return result;
}

// A hash of 32 bits (PCG).
uint particleHash(uint value) {
    const uint state = value * 747796405u + 2891336453u;
    const uint word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
    return (word >> 22u) ^ word;
}

// Random value `channel` of the particle of key `key` (Particle::key), uniform in [0, 1). The
// classic motion takes the channels 0…12; a shader of a project takes its own from 16 on.
float particleRandom(uint key, uint channel) {
    return (float)(particleHash(key + channel * 0x9E3779B9u) >> 8u) * (1.0 / 16777216.0);
}

// A direction within the cap of the cone around +Y whose half-angle has the cosine `cosSpread`,
// uniform over its solid angle; -1 — the whole sphere.
float3 particleConeDirection(float cosSpread, float u, float v) {
    const float y = cosSpread + (1.0 - cosSpread) * u;
    const float phi = v * 6.28318530718;
    const float r = sqrt(max(0.0, 1.0 - y * y));
    return float3(r * cos(phi), y, r * sin(phi));
}

// `local` given around +Y, turned so that +Y goes along `axis` (unit).
float3 particleAroundAxis(float3 local, float3 axis) {
    const float3 helper = abs(axis.y) < 0.99 ? float3(0.0, 1.0, 0.0) : float3(1.0, 0.0, 0.0);
    const float3 right = normalize(cross(helper, axis));
    const float3 forward = cross(axis, right);
    return right * local.x + axis * local.y + forward * local.z;
}

// The axes that look along `forward` (unit), +Y as near to the world's up as they can.
void particleLookAxes(float3 forward, out float3 right, out float3 up) {
    const float3 helper = abs(forward.y) < 0.99 ? float3(0.0, 1.0, 0.0) : float3(1.0, 0.0, 0.0);
    right = normalize(cross(helper, forward));
    up = cross(forward, right);
}

float4 particleQuaternion(float3 axis, float angle) {
    return float4(axis * sin(angle * 0.5), cos(angle * 0.5));
}

float4 particleQuaternionProduct(float4 a, float4 b) {
    return float4(a.w * b.xyz + b.w * a.xyz + cross(a.xyz, b.xyz), a.w * b.w - dot(a.xyz, b.xyz));
}

float3 particleRotate(float4 q, float3 v) {
    const float3 t = 2.0 * cross(q.xyz, v);
    return v + q.w * t + cross(q.xyz, t);
}

// The turbulence: a push that keeps turning, two waves per axis on a phase of the particle's own
// (they never repeat together within a life). Its velocity and its displacement after `age` are
// the integrals of the push, in closed form.
void particleTurbulence(float strength, float phase, float age, out float3 offset, out float3 velocity) {
    const float3 wave1 = float3(1.3, 1.7, 1.1);
    const float3 shift1 = float3(0.0, 4.1, 2.3);
    const float3 wave2 = float3(2.9, 3.7, 3.1);
    const float3 shift2 = float3(1.7, 0.3, 5.2);
    const float3 birth1 = wave1 * phase + shift1;
    const float3 now1 = wave1 * (phase + age) + shift1;
    const float3 birth2 = wave2 * phase + shift2;
    const float3 now2 = wave2 * (phase + age) + shift2;
    velocity = 0.5 * strength * ((cos(birth1) - cos(now1)) / wave1 + (cos(birth2) - cos(now2)) / wave2);
    offset = 0.5 * strength *
             (age * cos(birth1) / wave1 - (sin(now1) - sin(birth1)) / (wave1 * wave1) + age * cos(birth2) / wave2 -
              (sin(now2) - sin(birth2)) / (wave2 * wave2));
}

struct Particle {
    bool alive;      // false — the slot holds no particle now: draw nothing
    uint index;      // the number of the particle among those of its record's source
    uint key;        // of its random values (particleRandom)
    float age;       // s
    float lifetime;  // s
    float life;      // age / lifetime: 0 at birth, 1 at the end
    float3 position; // in the world
    float3 velocity; // in the world, m/s
    float3 right;    // its axes in the world (unit)
    float3 up;
    float3 forward;
    float size;      // m
    float4 color;    // the color of the emitter over the life × the tint of the record
    float4 rect;     // the part of the texture a quad shows: x, y, width, height
};

// The particle of instance `instanceId` of the draw: its record and its slot, and — when it lives —
// where it is, how it is turned, its size and its color by the classic motion.
Particle particleOf(uint instanceId) {
    Particle p;
    p.alive = false;
    p.index = 0u;
    p.key = 0u;
    p.age = 0.0;
    p.lifetime = 1.0;
    p.life = 0.0;
    p.position = float3(0.0, 0.0, 0.0);
    p.velocity = float3(0.0, 0.0, 0.0);
    p.right = float3(1.0, 0.0, 0.0);
    p.up = float3(0.0, 1.0, 0.0);
    p.forward = float3(0.0, 0.0, 1.0);
    p.size = 0.0;
    p.color = float4(0.0, 0.0, 0.0, 0.0);
    p.rect = float4(0.0, 0.0, 1.0, 1.0);

    const uint stride = max(particleMode.x, 1u);
    const uint slot = instanceId % stride;
    const ParticleRecord record = particleRecord(instanceId / stride);
    p.age = record.time.x - (float)slot * record.time.y;
    if (slot >= record.index.z || p.age < 0.0) { return p; }
    p.index = record.index.x + slot;
    p.key = particleHash(record.index.y ^ particleHash(p.index));
    p.lifetime = max(0.05, particleLife.x * (1.0 + particleLife.y * (particleRandom(p.key, 0u) * 2.0 - 1.0)));
    if (p.age >= p.lifetime) { return p; }
    p.alive = true;
    p.life = p.age / p.lifetime;

    // The source: its axes (columns) and its place in the world.
    const float3 sourceX = float3(record.source0.x, record.source1.x, record.source2.x);
    const float3 sourceY = float3(record.source0.y, record.source1.y, record.source2.y);
    const float3 sourceZ = float3(record.source0.z, record.source1.z, record.source2.z);
    const float3 sourcePlace = float3(record.source0.w, record.source1.w, record.source2.w);
    const bool inWorld = particleMode.y != 0u;

    // Where it was born: within the window of births, between where the window began and where
    // the source stood at its end; within the radius of birth around that.
    float3 origin = record.from.xyz;
    if (record.from.w > 0.0) {
        origin = lerp(record.from.xyz, sourcePlace, saturate(1.0 - (p.age - record.time.w) / record.from.w));
    }
    if (particleShape.y > 0.0) {
        const float3 direction = particleConeDirection(-1.0, particleRandom(p.key, 4u), particleRandom(p.key, 5u));
        origin += direction * (particleShape.y * pow(particleRandom(p.key, 6u), 1.0 / 3.0));
    }
    // How it flies: out of the cone around +Y of the source (in the world — as the source stood
    // at its birth), under gravity and the turbulence.
    float3 axis = float3(0.0, 1.0, 0.0);
    if (inWorld && dot(sourceY, sourceY) > 1.0e-12) { axis = normalize(sourceY); }
    const float speed = particleLife.z * (1.0 + particleLife.w * (particleRandom(p.key, 1u) * 2.0 - 1.0));
    const float3 cone = particleConeDirection(particleShape.x, particleRandom(p.key, 2u), particleRandom(p.key, 3u));
    const float3 launch = particleAroundAxis(cone, axis) * speed;
    float3 turbulenceOffset = float3(0.0, 0.0, 0.0);
    float3 turbulenceVelocity = float3(0.0, 0.0, 0.0);
    if (particleShape.z > 0.0) {
        particleTurbulence(
            particleShape.z, particleRandom(p.key, 7u) * 100.0, p.age, turbulenceOffset, turbulenceVelocity
        );
    }
    float3 position = origin + launch * p.age + 0.5 * particleGravity.xyz * p.age * p.age + turbulenceOffset;
    float3 velocity = launch + particleGravity.xyz * p.age + turbulenceVelocity;
    if (!inWorld) {
        position = sourceX * position.x + sourceY * position.y + sourceZ * position.z + sourcePlace;
        velocity = sourceX * velocity.x + sourceY * velocity.y + sourceZ * velocity.z;
    }
    p.position = position;
    p.velocity = velocity;
    p.size = lerp(particleSize.x, particleSize.y, p.life);
    p.color = lerp(particleStartColor, particleEndColor, p.life) * record.tint;
    p.rect = record.rect;

    // How it is turned. As its source stands (2), and where a look has no direction.
    p.right = dot(sourceX, sourceX) > 1.0e-12 ? normalize(sourceX) : float3(1.0, 0.0, 0.0);
    p.up = dot(sourceY, sourceY) > 1.0e-12 ? normalize(sourceY) : float3(0.0, 1.0, 0.0);
    p.forward = dot(sourceZ, sourceZ) > 1.0e-12 ? normalize(sourceZ) : float3(0.0, 0.0, 1.0);
    const uint orientation = particleMode.z;
    if (orientation == 0u) {
        // Along its flight: +Z along the velocity.
        if (dot(velocity, velocity) > 1.0e-10) {
            p.forward = normalize(velocity);
            particleLookAxes(p.forward, p.right, p.up);
        }
    } else if (orientation == 1u) {
        // A turn of its own from birth, spinning around an axis of its own.
        const float3 spinAxis = particleConeDirection(-1.0, particleRandom(p.key, 8u), particleRandom(p.key, 9u));
        const float3 turnAxis = particleConeDirection(-1.0, particleRandom(p.key, 10u), particleRandom(p.key, 11u));
        const float4 turn = particleQuaternionProduct(
            particleQuaternion(spinAxis, particleShape.w * p.age),
            particleQuaternion(turnAxis, particleRandom(p.key, 12u) * 6.28318530718)
        );
        p.right = particleRotate(turn, float3(1.0, 0.0, 0.0));
        p.up = particleRotate(turn, float3(0.0, 1.0, 0.0));
        p.forward = particleRotate(turn, float3(0.0, 0.0, 1.0));
    } else if (orientation == 3u) {
        // Facing the camera: +Z towards it.
        const float3 toCamera = cameraPosition.xyz - position;
        p.forward = dot(toCamera, toCamera) > 1.0e-12 ? normalize(toCamera) : float3(0.0, 0.0, 1.0);
        particleLookAxes(p.forward, p.right, p.up);
    }
    return p;
}

// The particle as the instance matrix of the instanced shaders: its rows are the columns of
// world ← particle (the axes × the size, the place) after the place of the mesh in the particle
// (particlePlace). A slot without a particle puts every vertex at one point: nothing is drawn.
float4x4 particleMatrix(Particle p) {
    if (!p.alive) {
        return float4x4(0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 1.0);
    }
    const float4x4 pose = float4x4(
        float4(p.right * p.size, 0.0), float4(p.up * p.size, 0.0), float4(p.forward * p.size, 0.0),
        float4(p.position, 1.0)
    );
    return mul(transpose(particlePlace), pose);
}
