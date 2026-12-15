// The instance of an instanced vertex shader. PANDA_INSTANCE_INPUTS goes at the end of the input
// struct of the vertex; instanceMatrix(input) is the instance transform in the convention of the
// instanced shaders — its rows are the columns of the matrix (mul(float4(position, 1), m)), the
// place of the instance is its row 3.
//
// One source gives two variants of a shader. Instanced: the instances are a stream of matrices
// (the second vertex stream: the columns at TEXCOORD3…6, after the vertex ones). Particle (the
// variant file defines PANDA_PARTICLE_VARIANT and includes the instanced one): the instances are
// the particles of an emitter, with no stream — the matrix of each is computed from its record
// (panda/particles.hlsli).
#ifdef PANDA_PARTICLE_VARIANT
#include "panda/particles.hlsli"
#define PANDA_INSTANCE_INPUTS uint instanceId : PANDA_PARTICLE_ID;
#define instanceMatrix(input) particleMatrix(particleOf((input).instanceId))
#else
#define PANDA_INSTANCE_INPUTS                                                                      \
    float4 iModel0 : TEXCOORD3;                                                                    \
    float4 iModel1 : TEXCOORD4;                                                                    \
    float4 iModel2 : TEXCOORD5;                                                                    \
    float4 iModel3 : TEXCOORD6;
#define instanceMatrix(input) float4x4((input).iModel0, (input).iModel1, (input).iModel2, (input).iModel3)
#endif
