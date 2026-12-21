#include "Panda/Terrain/TerrainResources.hpp"
#include "Panda/Assets/StaticResources.hpp"
#include "Panda/Extensions/Extensions.hpp"
#include "Panda/GameLogic/GameContext.hpp"
#include "Panda/Terrain/TerrainVertex.hpp"

#include "GrassPatches.hpp"

#include <cmath>

namespace Panda {

namespace {

    // Value noise summed over octaves on lattices of 4, 8, 16… cells that wrap: the period is
    // 1 along both axes. fx, fy — in [0, 1).
    float tilingFbm(float fx, float fy, uint32_t seed, int octaves) {
        const auto latticeHash = [](uint32_t x, uint32_t y, uint32_t latticeSeed) {
            uint32_t h = x * 374761393u + y * 668265263u + latticeSeed * 2246822519u;
            h = (h ^ (h >> 13)) * 1274126177u;
            return static_cast<float>((h ^ (h >> 16)) & 0xFFFFFFu) / 16777216.f;
        };
        const auto smooth = [](float t) { return t * t * (3.f - 2.f * t); };
        float sum = 0.f;
        float total = 0.f;
        float amplitude = 1.f;
        for (int octave = 0; octave < octaves; octave++) {
            const uint32_t cells = 4u << octave;
            const float gx = fx * static_cast<float>(cells);
            const float gy = fy * static_cast<float>(cells);
            const uint32_t x0 = static_cast<uint32_t>(gx) % cells;
            const uint32_t y0 = static_cast<uint32_t>(gy) % cells;
            const uint32_t x1 = (x0 + 1) % cells;
            const uint32_t y1 = (y0 + 1) % cells;
            const float tx = smooth(gx - std::floor(gx));
            const float ty = smooth(gy - std::floor(gy));
            const uint32_t octaveSeed = seed + static_cast<uint32_t>(octave) * 131u;
            const float a = latticeHash(x0, y0, octaveSeed);
            const float b = latticeHash(x1, y0, octaveSeed);
            const float c = latticeHash(x0, y1, octaveSeed);
            const float d = latticeHash(x1, y1, octaveSeed);
            sum += glm::mix(glm::mix(a, b, tx), glm::mix(c, d, tx), ty) * amplitude;
            total += amplitude;
            amplitude *= 0.45f;
        }
        return sum / total;
    }

} // namespace

float GrassPatches::noise(float u, float v) {
    return glm::clamp(tilingFbm(u - std::floor(u), v - std::floor(v), 200u, 3), 0.f, 1.f);
}

namespace Terrain {

    namespace Resources {

        AssetRef<ShaderAsset> shader;
        AssetRef<MaterialAsset> material;
        AssetRef<ShaderAsset> idsShader;
        AssetRef<MaterialAsset> idsMaterial;
        AssetRef<ShaderAsset> shadowDepthShader;
        Miren::VertexLayoutHandle vertexLayout{MIREN_INVALID_HANDLE};
        AssetRef<TextureAsset> noiseTexture;
        AssetRef<ShaderAsset> grassShader;
        AssetRef<MaterialAsset> grassMaterial;

        namespace {

            // Historical slots of the core sequence (StaticResources::initStaticResources
            // reserves them): they cannot change — the .mat files of projects store them.
            const AssetId SHADER_ID = 23;
            const AssetId MATERIAL_ID = 24;
            const AssetId IDS_SHADER_ID = 27;
            const AssetId IDS_MATERIAL_ID = 28;
            const AssetId NOISE_TEXTURE_ID = 38;
            const AssetId GRASS_SHADER_ID = 39;
            const AssetId GRASS_MATERIAL_ID = 40;
            const AssetId SHADOW_DEPTH_SHADER_ID = 53;

            // Tiling fbm noise 256² (value noise, lattices 4/8/16… with wrap — the period equals
            // the texture, REPEAT is seamless). The channels are independent patterns: R — grass
            // wind gusts (2 large smooth octaves: small ones jitter when scrolling), G — large
            // color patches (GrassPatches::noise — the bake of the far grass reads the same),
            // B — spare.
            Miren::TextureCreate makeNoiseTexture() {
                constexpr uint32_t noiseSize = 256;
                Foundation::Memory noiseData = Foundation::Memory::alloc(noiseSize * noiseSize * 4);
                uint8_t *noisePixels = static_cast<uint8_t *>(noiseData.data);
                for (uint32_t y = 0; y < noiseSize; y++) {
                    for (uint32_t x = 0; x < noiseSize; x++) {
                        const float fx = static_cast<float>(x) / noiseSize;
                        const float fy = static_cast<float>(y) / noiseSize;
                        uint8_t *texel = &noisePixels[(static_cast<size_t>(y) * noiseSize + x) * 4];
                        texel[0] = static_cast<uint8_t>(glm::clamp(tilingFbm(fx, fy, 100u, 2), 0.f, 1.f) * 255.f);
                        texel[1] = static_cast<uint8_t>(GrassPatches::noise(fx, fy) * 255.f);
                        texel[2] = static_cast<uint8_t>(glm::clamp(tilingFbm(fx, fy, 300u, 4), 0.f, 1.f) * 255.f);
                        texel[3] = 255;
                    }
                }
                Miren::TextureCreate create;
                create.m_data = noiseData;
                create.m_width = noiseSize;
                create.m_height = noiseSize;
                create.m_format = Miren::TextureFormat::RGBA8;
                // Mips: the noise is sampled at kilometers too — minification without a mip chain
                // shimmers.
                create.m_minFiltering = Miren::LINEAR_MIPMAP_LINEAR;
                create.m_magFiltering = Miren::LINEAR;
                create.m_wrap = Miren::REPEAT;
                create.m_numMips = 8;
                return create;
            }

            void init(AssetHandler &handler) {
                shader = handler.createAsset<ShaderAsset>(
                    SHADER_ID, "terrain-shaders/terrain.vert", "terrain-shaders/terrain.frag"
                );
                noiseTexture = handler.createAsset<TextureAsset>(NOISE_TEXTURE_ID, makeNoiseTexture());
                // The textures of the four layers: the ground is them at any distance. Empty — a
                // layer without a texture is drawn white (a terrain without a material of its own).
                const AssetRef<Asset> none;
                const MaterialField layer1Texture("layer1Texture", MaterialFieldType::TEXTURE, none);
                const MaterialField layer2Texture("layer2Texture", MaterialFieldType::TEXTURE, none);
                const MaterialField layer3Texture("layer3Texture", MaterialFieldType::TEXTURE, none);
                const MaterialField layer4Texture("layer4Texture", MaterialFieldType::TEXTURE, none);
                // The runtime slots (fed by TerrainAsset::render every frame): the splatmap of the
                // asset and its far grass — the distances, the maps and their UV. The defaults are
                // neutral: before the first frame the far grass is beyond the horizon.
                MaterialData materialData;
                materialData.inputs = {
                    layer1Texture,
                    layer2Texture,
                    layer3Texture,
                    layer4Texture,
                    MaterialField("farFade", MaterialFieldType::VEC4, Vec4(1.e6f, 2.e6f, 1.f, 0.f), true),
                    MaterialField("farMapUV", MaterialFieldType::VEC4, Vec4(1.f, 1.f, 0.f, 0.f), true),
                    MaterialField("splatmap", MaterialFieldType::TEXTURE, AssetRef<Asset>(), true),
                    MaterialField("farAbove", MaterialFieldType::TEXTURE, AssetRef<Asset>(), true),
                    MaterialField("farSide", MaterialFieldType::TEXTURE, AssetRef<Asset>(), true),
                    MaterialField("farExtra", MaterialFieldType::TEXTURE, AssetRef<Asset>(), true),
                    // Optional year of the grass: green-up and drying intervals, and the
                    // color of the dormant field. Empty intervals keep the authored colors.
                    MaterialField("grassSeason", MaterialFieldType::VEC4, Vec4()),
                    MaterialField("dryGrassColor", MaterialFieldType::COLOR, Vec4(0.46f, 0.46f, 0.46f, 1.f)),
                    MaterialField("farGrassContrast", MaterialFieldType::FLOAT, 0.f),
                };
                material = handler.createAsset<MaterialAsset>(MATERIAL_ID, materialData, shader);
                idsShader = handler.createAsset<ShaderAsset>(
                    IDS_SHADER_ID, "terrain-shaders/ids_terrain.vert", "default-shaders/ids.frag"
                );
                MaterialData idsMaterialData;
                idsMaterialData.inputs = {MaterialField("id", MaterialFieldType::UINT, 0u)};
                idsMaterial = handler.createAsset<MaterialAsset>(IDS_MATERIAL_ID, idsMaterialData, idsShader);
                shadowDepthShader = handler.createAsset<ShaderAsset>(
                    SHADOW_DEPTH_SHADER_ID, "terrain-shaders/shadow_depth_terrain.vert", "default-shaders/shadow_depth.frag"
                );
                // Grass: the blade shader and the material that carries the fields (the colors of
                // a layer and the wind are fed by TerrainFlora from FloraSettings/SceneWind every
                // frame, layer by layer).
                grassShader = handler.createAsset<ShaderAsset>(
                    GRASS_SHADER_ID, "terrain-shaders/grass.vert", "terrain-shaders/grass.frag"
                );
                MaterialData grassMaterialData;
                grassMaterialData.inputs = {
                    MaterialField("colorRoot", MaterialFieldType::COLOR, Vec4(0.07f, 0.2f, 0.05f, 1.f)),
                    MaterialField("colorTip", MaterialFieldType::COLOR, Vec4(0.42f, 0.62f, 0.22f, 1.f)),
                    MaterialField("colorExtra", MaterialFieldType::COLOR, Vec4(0.55f, 0.47f, 0.25f, 1.f)),
                    // Service vectors are strictly VEC4: COLOR goes through sRGB→linear on packing
                    // (a power curve), which turns phases/distances into nonsense.
                    MaterialField("windParams", MaterialFieldType::VEC4, Vec4(1.f, 0.f, 0.25f, 1.6f)),
                    MaterialField("timeFade", MaterialFieldType::VEC4, Vec4(0.f, 60.f, 80.f, 0.f)),
                    MaterialField("fadeCamera", MaterialFieldType::VEC4, Vec4(0.f, 0.f, 0.f, 0.f)),
                    MaterialField("grainParams", MaterialFieldType::VEC4, Vec4(0.18f, 0.f, 0.f, 0.f)),
                    MaterialField("grassSeasonTint", MaterialFieldType::COLOR, Vec4(), true),
                    MaterialField("doubleSided", MaterialFieldType::UINT, 1u),
                    MaterialField("noiseTexture", MaterialFieldType::TEXTURE, noiseTexture.asBaseAsset())
                };
                grassMaterial = handler.createAsset<MaterialAsset>(GRASS_MATERIAL_ID, grassMaterialData, grassShader);
                vertexLayout = Miren::createVertexLayout(TerrainVertex::createBufferLayoutData());

                Extensions &extensions = GameContext::getExtensions();
                // The lit shaders read the scene feature blocks: compiled per project with its
                // features, like the lit templates of the core (Extensions::sceneShaders).
                extensions.sceneShaders.add(shader, "terrain-shaders/terrain.vert.hlsl", "terrain-shaders/terrain.frag.hlsl");
                extensions.sceneShaders.add(grassShader, "terrain-shaders/grass.vert.hlsl", "terrain-shaders/grass.frag.hlsl");
                extensions.shaderTemplates.add({shader.getId(), "Terrain", material});
                extensions.meshLayouts.add({vertexLayout, shadowDepthShader, idsMaterial});
            }

            void release() {
                shader.reset();
                material.reset();
                idsShader.reset();
                idsMaterial.reset();
                shadowDepthShader.reset();
                noiseTexture.reset();
                grassShader.reset();
                grassMaterial.reset();
                Miren::deleteVertexLayout(vertexLayout);
                vertexLayout = Miren::VertexLayoutHandle{MIREN_INVALID_HANDLE};
            }

        } // namespace

        ResourceProvider provider() {
            ResourceProvider provider;
            provider.name = "terrain";
            provider.init = init;
            provider.release = release;
            return provider;
        }

    } // namespace Resources

} // namespace Terrain

} // namespace Panda
