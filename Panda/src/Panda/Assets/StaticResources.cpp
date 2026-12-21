#include "Panda/Assets/StaticResources.hpp"
#include "Panda/Renderer/SceneSeason.hpp"
#include "Panda/Extensions/Extensions.hpp"
#include "Panda/GameLogic/GameContext.hpp"
#include "Panda/Renderer/Vertex.hpp"
#include "Panda/Renderer/PrimitiveMeshes.hpp"
#include "Panda/GameLogic/Components/BaseComponents.hpp"

#include <fstream>
#include <sstream>
#include <vector>

namespace Panda {

namespace StaticResources {

    namespace {

        struct SkyVertex {
            glm::vec3 pos;

            SkyVertex(float x, float y, float z)
                : pos(x, y, z) {}
        };

        SceneShaderRegistry &sceneShaders() {
            return GameContext::getExtensions().sceneShaders;
        }

    } // namespace

    // The default sky: a picture around the camera (the cube the sky of every view is drawn on).
    static void createSky(AssetHandler *handler) {
        // The picture of the default sky, the sky of a studio — a stage that shows an asset, not a
        // place (the previews of the editor, a world without a sky in the World view): a plain
        // daylight that has no sun to follow, an equirect gradient zenith → horizon → ground
        // baked in code (there is no file in the resources).
        {
            constexpr uint32_t SKY_WIDTH = 64;
            constexpr uint32_t SKY_HEIGHT = 32;
            const glm::vec3 zenith(0.20f, 0.42f, 0.78f);
            const glm::vec3 horizon(0.74f, 0.83f, 0.92f);
            const glm::vec3 ground(0.34f, 0.32f, 0.30f);
            Foundation::Memory skyPixels = Foundation::Memory::alloc(SKY_WIDTH * SKY_HEIGHT * 4);
            uint8_t *pixel = static_cast<uint8_t *>(skyPixels.data);
            for (uint32_t row = 0; row < SKY_HEIGHT; row++) {
                // The top of the image is the zenith (v = 0.5 − asin(y)/π).
                const float elevation = 0.5f - (static_cast<float>(row) + 0.5f) / SKY_HEIGHT; // −0.5..0.5 of π
                const float t = glm::clamp(std::abs(elevation) * 2.f, 0.f, 1.f);
                const glm::vec3 color = elevation >= 0.f ? glm::mix(horizon, zenith, std::sqrt(t))
                                                         : glm::mix(horizon * 0.8f, ground, std::sqrt(t));
                for (uint32_t column = 0; column < SKY_WIDTH; column++) {
                    *pixel++ = static_cast<uint8_t>(color.r * 255.f);
                    *pixel++ = static_cast<uint8_t>(color.g * 255.f);
                    *pixel++ = static_cast<uint8_t>(color.b * 255.f);
                    *pixel++ = 255;
                }
            }
            Miren::TextureCreate skyTextureConfig;
            skyTextureConfig.m_data = skyPixels;
            skyTextureConfig.m_width = SKY_WIDTH;
            skyTextureConfig.m_height = SKY_HEIGHT;
            skyTextureConfig.m_format = Miren::TextureFormat::RGBA8_SRGB; // authored colors (sRGB)
            skyTextureConfig.m_minFiltering = Miren::TextureFiltering::LINEAR;
            skyTextureConfig.m_magFiltering = Miren::TextureFiltering::LINEAR;
            skyTextureConfig.m_wrap = Miren::TextureWrapMode::REPEAT;
            studioSkyTexture = handler->createAsset<TextureAsset>(BuiltinAsset::SKY_TEXTURE, skyTextureConfig);
        }
        // The sky of a picture (an equirectangular texture, LDR or .hdr, and its exposure): what a
        // sky material of a project is made with when its sky is a photograph. The default sky
        // is its material with the studio picture.
        AssetRef<ShaderAsset> defaultSkyShader = handler->createAsset<ShaderAsset>(
            BuiltinAsset::SKY_SHADER, "default-shaders/sky/sky_picture.vert", "default-shaders/sky/sky_picture.frag"
        );
        MaterialData skyData;
        skyData.inputs = {
            MaterialField("picture", MaterialFieldType::TEXTURE, studioSkyTexture.asBaseAsset()),
            MaterialField("exposure", MaterialFieldType::FLOAT, 1.f),
        };
        defaultSkyMaterial = handler->createAsset<MaterialAsset>(BuiltinAsset::SKY_MATERIAL, skyData, defaultSkyShader);
        SkyVertex vertices[24] = {
            // Front
            SkyVertex(-1.0f, -1.0f, 1.0f), // 0
            SkyVertex(1.0f, -1.0f, 1.0f),  // 1
            SkyVertex(1.0f, 1.0f, 1.0f),   // 2
            SkyVertex(-1.0f, 1.0f, 1.0f),  // 3
            // Back
            SkyVertex(-1.0f, -1.0f, -1.0f), // 4
            SkyVertex(-1.0f, 1.0f, -1.0f),  // 5
            SkyVertex(1.0f, 1.0f, -1.0f),   // 6
            SkyVertex(1.0f, -1.0f, -1.0f),  // 7
            // Top
            SkyVertex(-1.0f, 1.0f, -1.0f), // 8
            SkyVertex(-1.0f, 1.0f, 1.0f),  // 11
            SkyVertex(1.0f, 1.0f, 1.0f),   // 10
            SkyVertex(1.0f, 1.0f, -1.0f),  // 9
            // Bottom
            SkyVertex(-1.0f, -1.0f, -1.0f), // 12
            SkyVertex(1.0f, -1.0f, -1.0f),  // 13
            SkyVertex(1.0f, -1.0f, 1.0f),   // 14
            SkyVertex(-1.0f, -1.0f, 1.0f),  // 15
            // Left
            SkyVertex(-1.0f, -1.0f, -1.0f), // 16
            SkyVertex(-1.0f, -1.0f, 1.0f),  // 17
            SkyVertex(-1.0f, 1.0f, 1.0f),   // 18
            SkyVertex(-1.0f, 1.0f, -1.0f),  // 19
            // Right
            SkyVertex(1.0f, -1.0f, -1.0f), // 20
            SkyVertex(1.0f, 1.0f, -1.0f),  // 23
            SkyVertex(1.0f, 1.0f, 1.0f),   // 22
            SkyVertex(1.0f, -1.0f, 1.0f)   // 21
        };
        // clang-format off
        uint32_t indices[36] = {
            0, 2, 1, 2, 0, 3,       // Front
            4, 6, 5, 6, 4, 7,       // Back
            8, 10, 9, 10, 8, 11,    // Top
            12, 14, 13, 14, 12, 15, // Bottom
            16, 18, 17, 18, 16, 19, // Left
            20, 22, 21, 22, 20, 23  // Right
        };
        // clang-format on
        Miren::VertexBufferLayoutData skyLayoutData;
        skyLayoutData.pushVec3();
        Miren::VertexLayoutHandle skyLayoutHandle = Miren::createVertexLayout(skyLayoutData);
        Foundation::Memory verticesMemory = Foundation::Memory::copying(vertices, sizeof(SkyVertex) * 24);
        Foundation::Memory indicesMemory = Foundation::Memory::copying(indices, sizeof(uint32_t) * 36);
        MeshData skyMeshData(skyLayoutHandle, verticesMemory, 24 * sizeof(SkyVertex), indicesMemory, 36);
        defaultSkyMesh = handler->createAsset<RuntimeMeshAsset>(BuiltinAsset::SKY_MESH);
        defaultSkyMesh->update(skyMeshData);
    }

    // What fills a texture slot nothing was put into: every declared slot of a shader is bound.
    static void createPlaceholderTextures(AssetHandler *handler) {
        Foundation::Memory whiteTextureData = Foundation::Memory::alloc(sizeof(uint32_t));
        *(uint32_t *)whiteTextureData.data = 0xffffffff;
        Miren::TextureCreate whiteTextureCreate;
        whiteTextureCreate.m_data = whiteTextureData;
        whiteTexture = handler->createAsset<TextureAsset>(BuiltinAsset::WHITE_TEXTURE, whiteTextureCreate);
        Foundation::Memory blackTextureData = Foundation::Memory::alloc(sizeof(uint32_t));
        *(uint32_t *)blackTextureData.data = 0xFF000000;
        Miren::TextureCreate blackTextureCreate;
        blackTextureCreate.m_data = blackTextureData;
        blackTexture = handler->createAsset<TextureAsset>(BuiltinAsset::BLACK_TEXTURE, blackTextureCreate);
        Foundation::Memory flatNormalTextureData = Foundation::Memory::alloc(sizeof(uint32_t));
        *(uint32_t *)flatNormalTextureData.data = 0xFFFF8080;
        Miren::TextureCreate flatNormalTextureCreate;
        flatNormalTextureCreate.m_data = flatNormalTextureData;
        flatNormalTexture = handler->createAsset<TextureAsset>(BuiltinAsset::FLAT_NORMAL_TEXTURE, flatNormalTextureCreate);
        Foundation::Memory transparentTextureData = Foundation::Memory::alloc(sizeof(uint32_t));
        *(uint32_t *)transparentTextureData.data = 0x00000000;
        Miren::TextureCreate transparentTextureCreate;
        transparentTextureCreate.m_data = transparentTextureData;
        transparentTexture =
            handler->createAsset<TextureAsset>(BuiltinAsset::TRANSPARENT_TEXTURE, transparentTextureCreate);
        // The shadowMap slot without a shadow atlas (a preview, shadows off): a depth format — in
        // MSL the slot is depth2d — whose content is never read.
        Miren::TextureCreate shadowFallbackCreate;
        shadowFallbackCreate.m_format = Miren::TextureFormat::DEPTH32F;
        shadowFallbackCreate.m_width = 4;
        shadowFallbackCreate.m_height = 4;
        shadowFallbackCreate.m_wrap = Miren::CLAMP_TO_BORDER;
        shadowFallbackCreate.m_compare = Miren::COMPARE_LESS_EQUAL;
        shadowFallbackTexture = handler->createAsset<TextureAsset>(BuiltinAsset::SHADOW_FALLBACK_TEXTURE, shadowFallbackCreate);
        // The occlusionVolume slot without an occlusion volume: 1×1 "the sky is seen, nothing is in
        // the way".
        {
            Miren::TextureCreate occlusionFallbackCreate;
            occlusionFallbackCreate.m_format = Miren::TextureFormat::RGBA8;
            occlusionFallbackCreate.m_width = 1;
            occlusionFallbackCreate.m_height = 1;
            occlusionFallbackCreate.m_depth = 1; // volume: the shaders declare occlusionVolume as Texture3D
            occlusionFallbackCreate.m_minFiltering = Miren::LINEAR;
            occlusionFallbackCreate.m_magFiltering = Miren::LINEAR;
            occlusionFallbackCreate.m_wrap = Miren::CLAMP;
            const uint8_t occlusionFallbackPixel[4] = {255, 255, 255, 255};
            occlusionFallbackCreate.m_data = Foundation::Memory::copying(occlusionFallbackPixel, 4);
            occlusionFallbackTexture = handler->createAsset<TextureAsset>(BuiltinAsset::OCCLUSION_FALLBACK_TEXTURE, occlusionFallbackCreate);
        }
    }

    // The material shaders of the engine and the materials that carry their field sets (a
    // built-in shader has no reflection: the fields of a .mat are checked against its template).
    static void createMaterialTemplates(AssetHandler *handler) {
        defaultUnlitShader = handler->createAsset<ShaderAsset>(
            BuiltinAsset::UNLIT_SHADER, "default-shaders/default_unlit.vert", "default-shaders/default_unlit.frag"
        );
        // A texture field of a template is empty: a field without a texture is drawn with its
        // fallback (MaterialAsset::bindFields — white, a flat normal), and the form of a material
        // that does not name one says "None", not the name of a texture of the engine.
        MaterialData materialData;
        materialData.inputs = {MaterialField("baseColorTexture", MaterialFieldType::TEXTURE, AssetRef<Asset>())};
        defaultUnlitMaterial = handler->createAsset<MaterialAsset>(BuiltinAsset::UNLIT_MATERIAL, materialData, defaultUnlitShader);
        defaultLitShader = handler->createAsset<ShaderAsset>(
            BuiltinAsset::LIT_SHADER, "default-shaders/default_lit.vert", "default-shaders/default_lit.frag"
        );
        MaterialData litMaterialData;
        litMaterialData.inputs = {
            MaterialField("baseColorTexture", MaterialFieldType::TEXTURE, AssetRef<Asset>()),
            MaterialField("baseColorFactor", MaterialFieldType::COLOR, Vec4(1.f, 1.f, 1.f, 1.f)),
            MaterialField("metallicRoughnessTexture", MaterialFieldType::TEXTURE, AssetRef<Asset>()),
            MaterialField("metallicFactor", MaterialFieldType::FLOAT, 0.f),
            MaterialField("roughnessFactor", MaterialFieldType::FLOAT, 1.f),
            MaterialField("normalTexture", MaterialFieldType::TEXTURE, AssetRef<Asset>()),
            MaterialField("normalScale", MaterialFieldType::FLOAT, 1.f),
            MaterialField("occlusionTexture", MaterialFieldType::TEXTURE, AssetRef<Asset>()),
            MaterialField("occlusionStrength", MaterialFieldType::FLOAT, 1.f),
            MaterialField("emissiveTexture", MaterialFieldType::TEXTURE, AssetRef<Asset>()),
            MaterialField("emissiveFactor", MaterialFieldType::COLOR, Vec4(0.f, 0.f, 0.f, 1.f)),
            MaterialField("alphaMode", MaterialFieldType::UINT, 0u),
            MaterialField("alphaCutoff", MaterialFieldType::FLOAT, 0.5f),
            MaterialField("doubleSided", MaterialFieldType::UINT, 0u),
            // MATERIAL_FIELDS is packed in field order (std140), and the shaders declare the set
            // once, in panda/fields/lit.hlsli: a new field goes AT THE END, here and there
            // (checkTemplateFields compares the two). The templates that copy the set and add
            // fields of their own take the new field with it.
            MaterialField("emissiveIntensity", MaterialFieldType::FLOAT, 1.f),
            MaterialField("transmissionFactor", MaterialFieldType::FLOAT, 0.f)
        };
        defaultLitMaterial = handler->createAsset<MaterialAsset>(BuiltinAsset::LIT_MATERIAL, litMaterialData, defaultLitShader);
        // Metallic-roughness: the vertex shader and the field set are the lit ones.
        defaultPbrShader = handler->createAsset<ShaderAsset>(
            BuiltinAsset::PBR_SHADER, "default-shaders/default_lit.vert", "default-shaders/default_pbr.frag"
        );
        sceneShaders().add(defaultLitShader, "default-shaders/default_lit.vert.hlsl", "default-shaders/default_lit.frag.hlsl");
        sceneShaders().add(defaultPbrShader, "default-shaders/default_lit.vert.hlsl", "default-shaders/default_pbr.frag.hlsl");
        ShaderTemplateRegistry &templates = GameContext::getExtensions().shaderTemplates;
        templates.add({defaultUnlitShader.getId(), "Unlit", defaultUnlitMaterial});
        templates.add({defaultLitShader.getId(), "Lit", defaultLitMaterial});
        templates.add({defaultPbrShader.getId(), "PBR", defaultLitMaterial}); // the same field set
        // The template of Sky Picture names no picture, like every template: a sky material of a
        // project is a plain white sky until its photograph is chosen. The studio picture is the
        // default sky's own (defaultSkyMaterial), not a value a project material starts with.
        MaterialData skyPictureData;
        skyPictureData.inputs = {
            MaterialField("picture", MaterialFieldType::TEXTURE, AssetRef<Asset>()),
            MaterialField("exposure", MaterialFieldType::FLOAT, 1.f),
        };
        templates.add(
            {BuiltinAsset::SKY_SHADER, "Sky Picture",
             handler->createRuntimeAsset<MaterialAsset>(skyPictureData, AssetRef<ShaderAsset>(BuiltinAsset::SKY_SHADER))}
        );
    }

    // The passes a tool draws a world with besides its picture: the mask of the selected
    // geometry and the ids of the entities under the pixels (RenderingMode::IDS).
    static void createToolPasses(AssetHandler *handler) {
        AssetRef<ShaderAsset> selectedGeometryShader = handler->createAsset<ShaderAsset>(
            BuiltinAsset::SELECTED_GEOMETRY_SHADER, "default-shaders/selection_map.vert", "default-shaders/selection_map.frag"
        );
        MaterialData materialData;
        materialData.inputs = {MaterialField("baseColorTexture", MaterialFieldType::TEXTURE, whiteTexture.asBaseAsset())
        };
        selectedGeometryMaterial =
            handler->createAsset<MaterialAsset>(BuiltinAsset::SELECTED_GEOMETRY_MATERIAL, materialData, selectedGeometryShader);
        AssetRef<ShaderAsset> idsShader =
            handler->createAsset<ShaderAsset>(BuiltinAsset::IDS_SHADER, "default-shaders/ids.vert", "default-shaders/ids.frag");
        // The ids of entities drawn together, each instance with its own (RenderSystem::MeshList):
        // the stream of instanceMat4IdLayout.
        AssetRef<ShaderAsset> idsInstancedShader = handler->createAsset<ShaderAsset>(
            BuiltinAsset::IDS_INSTANCED_SHADER, "default-shaders/ids_instanced.vert", "default-shaders/ids.frag"
        );
        idsShader->setInstancedVariant(idsInstancedShader.asBaseAsset());
        materialData.inputs = {MaterialField("id", MaterialFieldType::UINT, 0u)};
        idsMaterial = handler->createAsset<MaterialAsset>(BuiltinAsset::IDS_MATERIAL, materialData, idsShader);
    }

    // The shaders of the pipeline behind the camera — the final pass, the bloom pyramid, the auto
    // exposure. They are not materials a user picks.
    static void createPostprocessing(AssetHandler *handler) {
        // The implicit final HDR→screen pass (executed by the pipeline; do NOT add it to the shader
        // combo box).
        tonemapShader = handler->createAsset<ShaderAsset>(
            BuiltinAsset::TONEMAP_SHADER, "default-shaders/postprocess.vert", "default-shaders/tonemap.frag"
        );
        MaterialData emptyPassData;
        tonemapMaterial = handler->createAsset<MaterialAsset>(BuiltinAsset::TONEMAP_MATERIAL, emptyPassData, tonemapShader);
        // The pyramid of the built-in bloom (BloomRenderer): engine shaders without materials, the
        // uniforms are bound directly; they are not shown to the user.
        bloomDownsampleShader = handler->createAsset<ShaderAsset>(
            BuiltinAsset::BLOOM_DOWNSAMPLE_SHADER, "default-shaders/postprocess.vert", "default-shaders/bloom_downsample.frag"
        );
        bloomUpsampleAddShader = handler->createAsset<ShaderAsset>(
            BuiltinAsset::BLOOM_UPSAMPLE_ADD_SHADER, "default-shaders/postprocess.vert", "default-shaders/bloom_upsample_add.frag"
        );
        bloomApplyShader = handler->createAsset<ShaderAsset>(
            BuiltinAsset::BLOOM_APPLY_SHADER, "default-shaders/postprocess.vert", "default-shaders/bloom_apply.frag"
        );
        // Auto exposure (ExposureRenderer): measure → reduce → adapt → apply.
        exposureMeasureShader = handler->createAsset<ShaderAsset>(
            BuiltinAsset::EXPOSURE_MEASURE_SHADER, "default-shaders/postprocess.vert", "default-shaders/exposure_measure.frag"
        );
        exposureReduceShader = handler->createAsset<ShaderAsset>(
            BuiltinAsset::EXPOSURE_REDUCE_SHADER, "default-shaders/postprocess.vert", "default-shaders/exposure_reduce.frag"
        );
        exposureAdaptShader = handler->createAsset<ShaderAsset>(
            BuiltinAsset::EXPOSURE_ADAPT_SHADER, "default-shaders/postprocess.vert", "default-shaders/exposure_adapt.frag"
        );
        exposureApplyShader = handler->createAsset<ShaderAsset>(
            BuiltinAsset::EXPOSURE_APPLY_SHADER, "default-shaders/postprocess.vert", "default-shaders/exposure_apply.frag"
        );
    }

    // Greyboxing primitives: unit meshes and the checker material they wear.
    static void createPrimitives(AssetHandler *handler) {
        // Procedural checker 256²: a 64px cell (4×4 per texture → 25 cm on a 1 m face),
        // two shades of gray; sRGB + a full mip pyramid (minification without shimmer).
        constexpr uint32_t checkerSize = 256;
        constexpr uint32_t cellPixels = 64;
        Foundation::Memory checkerData =
            Foundation::Memory::alloc(checkerSize * checkerSize * sizeof(uint32_t));
        uint32_t *pixels = static_cast<uint32_t *>(checkerData.data);
        for (uint32_t y = 0; y < checkerSize; y++) {
            for (uint32_t x = 0; x < checkerSize; x++) {
                const bool light = ((x / cellPixels) + (y / cellPixels)) % 2 == 0;
                pixels[y * checkerSize + x] = light ? 0xFFB4B4B4 : 0xFF787878;
            }
        }
        Miren::TextureCreate checkerCreate;
        checkerCreate.m_data = checkerData;
        checkerCreate.m_width = checkerSize;
        checkerCreate.m_height = checkerSize;
        checkerCreate.m_format = Miren::TextureFormat::RGBA8_SRGB;
        checkerCreate.m_minFiltering = Miren::LINEAR_MIPMAP_LINEAR;
        checkerCreate.m_magFiltering = Miren::LINEAR;
        checkerCreate.m_wrap = Miren::REPEAT;
        checkerCreate.m_numMips = 8;
        checkerTexture = handler->createAsset<TextureAsset>(BuiltinAsset::CHECKER_TEXTURE, checkerCreate);

        MaterialData primitiveMaterialData;
        primitiveMaterialData.inputs = defaultLitMaterial->getData().inputs;
        for (MaterialField &field : primitiveMaterialData.inputs) {
            if (field.name == "baseColorTexture") { field.value = checkerTexture.asBaseAsset(); }
        }
        primitiveMaterial =
            handler->createAsset<MaterialAsset>(BuiltinAsset::PRIMITIVE_MATERIAL, primitiveMaterialData, defaultLitShader);

        cubeMesh = handler->createAsset<RuntimeMeshAsset>(BuiltinAsset::CUBE_MESH);
        cubeMesh->update(PrimitiveMeshes::buildCube());
        sphereMesh = handler->createAsset<RuntimeMeshAsset>(BuiltinAsset::SPHERE_MESH);
        sphereMesh->update(PrimitiveMeshes::buildSphere());
        capsuleMesh = handler->createAsset<RuntimeMeshAsset>(BuiltinAsset::CAPSULE_MESH);
        capsuleMesh->update(PrimitiveMeshes::buildCapsule());
        planeMesh = handler->createAsset<RuntimeMeshAsset>(BuiltinAsset::PLANE_MESH);
        planeMesh->update(PrimitiveMeshes::buildPlane());
        cylinderMesh = handler->createAsset<RuntimeMeshAsset>(BuiltinAsset::CYLINDER_MESH);
        cylinderMesh->update(PrimitiveMeshes::buildCylinder());
    }

    // Instancing: the lit template with the instance matrix in a second vertex stream.
    static void createInstancing(AssetHandler *handler) {
        instancedLitShader = handler->createAsset<ShaderAsset>(
            BuiltinAsset::INSTANCED_LIT_SHADER, "default-shaders/default_lit_instanced.vert", "default-shaders/default_lit.frag"
        );
        MaterialData instancedLitMaterialData;
        instancedLitMaterialData.inputs = defaultLitMaterial->getData().inputs;
        instancedLitMaterial =
            handler->createAsset<MaterialAsset>(BuiltinAsset::INSTANCED_LIT_MATERIAL, instancedLitMaterialData, instancedLitShader);
        // Instance stream: columns of the instance transform matrix (glm::mat4, column-major).
        Miren::VertexBufferLayoutData instanceLayoutData;
        instanceLayoutData.pushVec4();
        instanceLayoutData.pushVec4();
        instanceLayoutData.pushVec4();
        instanceLayoutData.pushVec4();
        instanceMat4Layout = Miren::createVertexLayout(instanceLayoutData);
        // The same matrix and the id of the entity it places: the stream of the picking pass of
        // entities drawn together.
        instanceLayoutData.pushUInt(1);
        instanceMat4IdLayout = Miren::createVertexLayout(instanceLayoutData);
        // Instanced variant of the PBR template: the same fragment shader, a vertex shader with
        // instance attributes (PBR and lit share the vertex shader — they share the instanced
        // version as well). The flora renderer uses it to draw the user's PBR materials
        // (generated by the import) without manual reconfiguration.
        instancedPbrShader = handler->createAsset<ShaderAsset>(
            BuiltinAsset::INSTANCED_PBR_SHADER, "default-shaders/default_lit_instanced.vert",
            "default-shaders/default_pbr.frag"
        );
        // Instanced variants are a property of the template shaders: the instanced draw of
        // Renderer3D asks the shader itself for the variant and knows no specific templates.
        defaultLitShader->setInstancedVariant(instancedLitShader.asBaseAsset());
        defaultPbrShader->setInstancedVariant(instancedPbrShader.asBaseAsset());
        sceneShaders().add(
            instancedLitShader, "default-shaders/default_lit_instanced.vert.hlsl", "default-shaders/default_lit.frag.hlsl"
        );
        sceneShaders().add(
            instancedPbrShader, "default-shaders/default_lit_instanced.vert.hlsl", "default-shaders/default_pbr.frag.hlsl"
        );
    }

    // The depth passes of the shadows (RenderingMode::SHADOW_DEPTH), chosen by the vertex layout
    // of the caster; the masked variants cut the alpha mask out by the fields of its material.
    static void createShadowDepth(AssetHandler *handler) {
        shadowDepthShader = handler->createAsset<ShaderAsset>(
            BuiltinAsset::SHADOW_DEPTH_SHADER, "default-shaders/shadow_depth.vert", "default-shaders/shadow_depth.frag"
        );
        shadowDepthMaskedShader = handler->createAsset<ShaderAsset>(
            BuiltinAsset::SHADOW_DEPTH_MASKED_SHADER, "default-shaders/shadow_depth.vert", "default-shaders/shadow_depth_masked.frag"
        );
        shadowDepthInstancedShader = handler->createAsset<ShaderAsset>(
            BuiltinAsset::SHADOW_DEPTH_INSTANCED_SHADER, "default-shaders/shadow_depth_instanced.vert", "default-shaders/shadow_depth.frag"
        );
        shadowDepthInstancedMaskedShader = handler->createAsset<ShaderAsset>(
            BuiltinAsset::SHADOW_DEPTH_INSTANCED_MASKED_SHADER, "default-shaders/shadow_depth_instanced.vert", "default-shaders/shadow_depth_masked.frag"
        );
    }

    // Vegetation: the materials of an exported tree and of grass (the crown, the tufts) and the
    // impostor of a distant tree — its bake and its billboard (context/vegetation.md).
    static void createVegetation(AssetHandler *handler) {
        // Impostor flora: normal baking (the shared lit vertex shader; the pass of the crown is
        // below, with the crown) + the billboard.
        floraImposterNormalShader = handler->createAsset<ShaderAsset>(
            BuiltinAsset::FLORA_IMPOSTER_NORMAL_SHADER, "default-shaders/default_lit.vert",
            "default-shaders/flora_imposter_normal.frag"
        );
        floraImposterNormalSolidShader = handler->createAsset<ShaderAsset>(
            BuiltinAsset::FLORA_IMPOSTER_NORMAL_SOLID_SHADER, "default-shaders/default_lit.vert",
            "default-shaders/flora_imposter_normal_solid.frag"
        );
        floraBillboardShader = handler->createAsset<ShaderAsset>(
            BuiltinAsset::FLORA_BILLBOARD_SHADER, "default-shaders/flora_billboard.vert",
            "default-shaders/flora_billboard.frag"
        );
        Miren::VertexBufferLayoutData billboardLayoutData;
        billboardLayoutData.pushVec2(); // corner
        billboardLayoutData.pushVec2(); // uv (v=0 — the top of the atlas)
        floraBillboardVertexLayout = Miren::createVertexLayout(billboardLayoutData);
        // Billboard quad: x ∈ [-0.5..0.5], y ∈ [0..1] (the bottom is on the ground).
        const float quadVertices[] = {
            -0.5f, 0.f, 0.f, 1.f, //
            0.5f,  0.f, 1.f, 1.f, //
            0.5f,  1.f, 1.f, 0.f, //
            -0.5f, 1.f, 0.f, 0.f, //
        };
        const uint32_t quadIndices[] = {0, 1, 2, 0, 2, 3};
        MeshData quadMesh(
            floraBillboardVertexLayout,
            Foundation::Memory::copying(quadVertices, sizeof(quadVertices)),
            sizeof(quadVertices),
            Foundation::Memory::copying(quadIndices, sizeof(quadIndices)), 6
        );
        quadMesh.vertexStride = sizeof(float) * 4;
        floraBillboardMesh = handler->createAsset<RuntimeMeshAsset>(BuiltinAsset::FLORA_BILLBOARD_MESH);
        floraBillboardMesh->update(quadMesh);

        // The material of the impostor flora billboards (a quad + mat4 instances, the generic
        // submitInstanced): the runtime slots are fed by the owner per species — the bake
        // atlases and the frame parameters; doubleSided — the quad always faces the camera.
        MaterialData billboardMaterialData;
        billboardMaterialData.inputs = {
            MaterialField("sizeParams", MaterialFieldType::VEC4, Vec4(1.f, 1.f, 0.f, 8.f), true),
            MaterialField("cameraLocal", MaterialFieldType::VEC4, Vec4(0.f, 0.f, 0.f, 0.f), true),
            MaterialField("fadeParams", MaterialFieldType::VEC4, Vec4(1.e6f, 2.e6f, 0.f, 0.f), true),
            MaterialField("doubleSided", MaterialFieldType::UINT, 1u),
            // The crown surface of the species (x — metallic, y — roughness): the billboard's
            // Cook-Torrance = that of the mesh crown. The depth shaders read the PREFIX of the
            // blob — the field goes strictly after doubleSided, before the textures.
            MaterialField("surfaceParams", MaterialFieldType::VEC4, Vec4(0.f, 1.f, 0.f, 0.f), true),
            // The crown of the species as a volume (FloraCrown, panda/foliage.hlsli): xyz — the
            // middle of the foliage box in the space of the model; then x — its horizontal
            // radius, y — its vertical one (m), z — how much of the sun a meter of it takes.
            MaterialField("crownCenter", MaterialFieldType::VEC4, Vec4(0.f, 0.f, 0.f, 0.f), true),
            MaterialField("crownShape", MaterialFieldType::VEC4, Vec4(0.f, 0.f, 0.f, 0.f), true),
            MaterialField("imposterColorTexture", MaterialFieldType::TEXTURE, AssetRef<Asset>(), true),
            MaterialField("imposterNormalTexture", MaterialFieldType::TEXTURE, AssetRef<Asset>(), true),
        };
        floraBillboardMaterial = handler->createAsset<MaterialAsset>(
            BuiltinAsset::FLORA_BILLBOARD_MATERIAL, billboardMaterialData, floraBillboardShader
        );
        // Foliage clusters (tree exports): the cluster cards of the crown, the leaves are a baked
        // tile of points. A vertex shader of its own — the cards sway in the wind (with the same
        // gust wave as the flutter/flashes of the fragment shader).
        vegCrownShader = handler->createAsset<ShaderAsset>(
            BuiltinAsset::VEG_CROWN_SHADER, "default-shaders/veg_crown.vert", "default-shaders/veg_crown.frag"
        );
        // The carrier of the veg_crown field template (the pbr set + the crown parameters):
        // choosing the shader in the editor synchronizes the material fields with this set AND its
        // values. The crown defaults go on top of the lit set — the material is valid right after
        // the switch: double-sided, a MASK cutout by the tile mask, the roughness of a leaf blade
        // (the lit default of 1.0 kills the foliage specular; a quarter turns leaves in the sun white).
        MaterialData vegCrownMaterialData;
        vegCrownMaterialData.inputs = defaultLitMaterial->getData().inputs;
        vegCrownMaterialData.getField("doubleSided").value = 1u;
        vegCrownMaterialData.getField("alphaMode").value = 1u;
        vegCrownMaterialData.getField("roughnessFactor").value = 0.5f;
        vegCrownMaterialData.inputs.push_back(
            MaterialField("viewFade", MaterialFieldType::FLOAT, 0.25f)
        );
        // Foliage wind (per-leaf oscillation of the normals + card sway).
        // The names are SYSTEM ones: the values are set by the engine (SceneWind — the world wind),
        // the field defaults apply only until a system value is published.
        vegCrownMaterialData.inputs.push_back(
            MaterialField("windStrength", MaterialFieldType::FLOAT, 0.4f)
        );
        vegCrownMaterialData.inputs.push_back(
            MaterialField("windGustiness", MaterialFieldType::FLOAT, 0.6f)
        );
        // The leaf lighting basis: the card plane (0) ↔ the crown volume normal (1) —
        // the crown vertex normal stores the volume (an ellipsoid), the fraction is tuned live.
        vegCrownMaterialData.inputs.push_back(
            MaterialField("canopyNormal", MaterialFieldType::FLOAT, 0.6f)
        );
        // Leaf translucency: the fraction of the sun passing through the blade when the sun is
        // behind the leaf relative to the camera (a silhouette against the sun, thin spots); it is
        // attenuated by the shadow and the volume.
        vegCrownMaterialData.inputs.push_back(
            MaterialField("translucency", MaterialFieldType::FLOAT, 0.35f)
        );
        // Seasons (panda/season.hlsli, context/vegetation.md): the year of the world is a SYSTEM
        // field (SceneSeason; the default — summer — applies in a world that has no season), the
        // rest says how the leaves of this species live through it. Evergreen by default: a
        // crown changes with the year only when its material says so (seasonal). A time is a
        // phase of the year, a length a share of it; the colors are authored as every COLOR
        // field is (sRGB, linear in the shader).
        vegCrownMaterialData.inputs.push_back(
            MaterialField("seasonPhase", MaterialFieldType::FLOAT, SceneSeason::SUMMER)
        );
        vegCrownMaterialData.inputs.push_back(MaterialField("seasonal", MaterialFieldType::UINT, 0u));
        const std::pair<const char *, float> seasonNumbers[] = {
            {"seasonLeafOutStart", 0.04f}, {"seasonLeafOutEnd", 0.12f}, {"seasonTurnStart", 0.52f},
            {"seasonTurnEnd", 0.64f},      {"seasonTurnLength", 0.04f}, {"seasonColorBShare", 0.3f},
            {"seasonHoldA", 0.05f},        {"seasonHoldB", 0.08f},      {"seasonHoldSpread", 0.6f},
            {"seasonTreeSpread", 0.03f},
        };
        for (const auto &[name, value] : seasonNumbers) {
            vegCrownMaterialData.inputs.push_back(MaterialField(name, MaterialFieldType::FLOAT, value));
        }
        vegCrownMaterialData.inputs.push_back(
            MaterialField("seasonColorA", MaterialFieldType::COLOR, Vec4(0.86f, 0.68f, 0.12f, 1.f))
        );
        vegCrownMaterialData.inputs.push_back(
            MaterialField("seasonColorB", MaterialFieldType::COLOR, Vec4(0.72f, 0.20f, 0.08f, 1.f))
        );
        // The crown as a volume of leaves (panda/foliage.hlsli): how much of the sun a meter of
        // its depth takes. Half of the light per 1.4 m is a broadleaved tree in leaf — the tree
        // the cards stand for, not the count of the cards.
        vegCrownMaterialData.inputs.push_back(MaterialField("crownDensity", MaterialFieldType::FLOAT, 0.5f));
        // The leaf map of the tile: which leaf every texel belongs to (r — its id; 0 — wood).
        // Without one the whole card is a leaf.
        vegCrownMaterialData.inputs.push_back(
            MaterialField("leafMapTexture", MaterialFieldType::TEXTURE, AssetRef<Asset>())
        );
        // The crown normal tile lives in the STANDARD normalTexture slot of the lit set (rgb —
        // the leaf/needle normal, a — the leaf random; baked by ShootBaker) — there is no separate
        // field, the slot default is a flat normal.
        vegCrownMaterial =
            handler->createAsset<MaterialAsset>(BuiltinAsset::VEG_CROWN_MATERIAL, vegCrownMaterialData, vegCrownShader);
        // Instanced variant of the crown: the flora (Mesh layers) draws trees as instances —
        // Renderer3D swaps the shader for the variant of the same template (the fragment shader is
        // shared).
        instancedVegCrownShader = handler->createAsset<ShaderAsset>(
            BuiltinAsset::INSTANCED_VEG_CROWN_SHADER, "default-shaders/veg_crown_instanced.vert", "default-shaders/veg_crown.frag"
        );
        // Vegetation grass (tufts of intersecting billboards): cutout of the user
        // texture + vertex wind + view fade. The template = the lit set with MASK and
        // doubleSided + the grass fields at the end; the user switches the "grass" material from
        // the import to this shader manually (like the crown).
        vegGrassShader = handler->createAsset<ShaderAsset>(
            BuiltinAsset::VEG_GRASS_SHADER, "default-shaders/veg_grass.vert", "default-shaders/veg_grass.frag"
        );
        MaterialData vegGrassMaterialData;
        vegGrassMaterialData.inputs = defaultLitMaterial->getData().inputs;
        vegGrassMaterialData.getField("alphaMode").value = 1u;
        vegGrassMaterialData.getField("doubleSided").value = 1u;
        vegGrassMaterialData.inputs.push_back(
            MaterialField("viewFade", MaterialFieldType::FLOAT, 0.25f)
        );
        // Wind — system names (the values are set by the engine, SceneWind), as for the crown.
        vegGrassMaterialData.inputs.push_back(
            MaterialField("windStrength", MaterialFieldType::FLOAT, 0.4f)
        );
        vegGrassMaterialData.inputs.push_back(
            MaterialField("windGustiness", MaterialFieldType::FLOAT, 0.6f)
        );
        // The root→tip tuft gradient is a MATERIAL one (by the height fraction COLOR_0.a): Lab and
        // the editor turn the same controls, a dark root gives volume without rebaking the
        // vertices.
        vegGrassMaterialData.inputs.push_back(
            MaterialField("rootColor", MaterialFieldType::COLOR, Vec4(0.20f, 0.28f, 0.10f, 1.f))
        );
        vegGrassMaterialData.inputs.push_back(
            MaterialField("tipColor", MaterialFieldType::COLOR, Vec4(0.45f, 0.55f, 0.22f, 1.f))
        );
        // Dissolve distances of the mesh grass: the default is "do not fade out" (previews/ordinary
        // worlds); the flora sets them as a runtime field on the GrassMesh layers.
        vegGrassMaterialData.inputs.push_back(
            MaterialField("grassFade", MaterialFieldType::VEC4, Vec4(1.e6f, 2.e6f, 0.f, 0.f))
        );
        vegGrassMaterialData.inputs.push_back(MaterialField("grassSeasonTint", MaterialFieldType::COLOR, Vec4(), true));
        vegGrassMaterial =
            handler->createAsset<MaterialAsset>(BuiltinAsset::VEG_GRASS_MATERIAL, vegGrassMaterialData, vegGrassShader);
        instancedVegGrassShader = handler->createAsset<ShaderAsset>(
            BuiltinAsset::INSTANCED_VEG_GRASS_SHADER, "default-shaders/veg_grass_instanced.vert", "default-shaders/veg_grass.frag"
        );
        vegCrownShader->setInstancedVariant(instancedVegCrownShader.asBaseAsset());
        vegGrassShader->setInstancedVariant(instancedVegGrassShader.asBaseAsset());
        // Depth variants of the crown: its shadow goes with its leaves (panda/season.hlsli), which
        // the builtin masked pass cannot know.
        vegCrownShadowShader = handler->createAsset<ShaderAsset>(
            BuiltinAsset::VEG_CROWN_SHADOW_SHADER, "default-shaders/veg_crown_shadow.vert",
            "default-shaders/veg_crown_shadow.frag"
        );
        instancedVegCrownShadowShader = handler->createAsset<ShaderAsset>(
            BuiltinAsset::INSTANCED_VEG_CROWN_SHADOW_SHADER, "default-shaders/veg_crown_shadow_instanced.vert",
            "default-shaders/veg_crown_shadow.frag"
        );
        vegCrownShader->setShadowVariant(vegCrownShadowShader.asBaseAsset());
        instancedVegCrownShader->setShadowVariant(instancedVegCrownShadowShader.asBaseAsset());
        // Depth variant of the impostor billboard (the forest shadow beyond Flora Distance): the
        // quad turns towards the light in its own vertex shader — the builtin shadow_depth does not
        // fit.
        floraBillboardShadowShader = handler->createAsset<ShaderAsset>(
            BuiltinAsset::FLORA_BILLBOARD_SHADOW_SHADER, "default-shaders/flora_billboard_shadow.vert",
            "default-shaders/flora_billboard_shadow.frag"
        );
        floraBillboardShader->setShadowVariant(floraBillboardShadowShader.asBaseAsset());
        // The normal pass of the impostor bake for the veg_crown crown: the crown vertex shader
        // (the wind is muted by the bake) + the normal of every leaf from the normal tile — the
        // billboard repeats the foliage of the mesh (FloraImposter::bakeTile).
        floraImposterNormalCrownShader = handler->createAsset<ShaderAsset>(
            BuiltinAsset::FLORA_IMPOSTER_NORMAL_CROWN_SHADER, "default-shaders/veg_crown.vert",
            "default-shaders/flora_imposter_normal_crown.frag"
        );
        sceneShaders().add(vegCrownShader, "default-shaders/veg_crown.vert.hlsl", "default-shaders/veg_crown.frag.hlsl");
        sceneShaders().add(
            instancedVegCrownShader, "default-shaders/veg_crown_instanced.vert.hlsl", "default-shaders/veg_crown.frag.hlsl"
        );
        sceneShaders().add(vegGrassShader, "default-shaders/veg_grass.vert.hlsl", "default-shaders/veg_grass.frag.hlsl");
        sceneShaders().add(
            instancedVegGrassShader, "default-shaders/veg_grass_instanced.vert.hlsl", "default-shaders/veg_grass.frag.hlsl"
        );
        sceneShaders().add(
            floraBillboardShader, "default-shaders/flora_billboard.vert.hlsl", "default-shaders/flora_billboard.frag.hlsl"
        );
        sceneShaders().add(
            floraBillboardShadowShader, "default-shaders/flora_billboard_shadow.vert.hlsl",
            "default-shaders/flora_billboard_shadow.frag.hlsl"
        );
        sceneShaders().add(
            floraImposterNormalCrownShader, "default-shaders/veg_crown.vert.hlsl",
            "default-shaders/flora_imposter_normal_crown.frag.hlsl"
        );
        ShaderTemplateRegistry &templates = GameContext::getExtensions().shaderTemplates;
        templates.add({vegCrownShader.getId(), "Vegetation Crown", vegCrownMaterial});
        templates.add({vegGrassShader.getId(), "Vegetation Grass", vegGrassMaterial});
    }

    // The particle variants of the templates (ShaderAsset::setParticleVariant): the vertex shader
    // of the instanced variant compiled with PANDA_PARTICLE_VARIANT, the fragment shader shared — the
    // meshes of a particle that is a world are drawn by them (Renderer3D::submitParticles). And
    // the depth passes of such particles: the crown's own, the builtin one for the rest.
    static void createParticleVariants(AssetHandler *handler) {
        AssetRef<ShaderAsset> particleLitShader = handler->createAsset<ShaderAsset>(
            BuiltinAsset::PARTICLE_LIT_SHADER, "default-shaders/default_lit_particle.vert", "default-shaders/default_lit.frag"
        );
        AssetRef<ShaderAsset> particlePbrShader = handler->createAsset<ShaderAsset>(
            BuiltinAsset::PARTICLE_PBR_SHADER, "default-shaders/default_lit_particle.vert", "default-shaders/default_pbr.frag"
        );
        AssetRef<ShaderAsset> particleVegCrownShader = handler->createAsset<ShaderAsset>(
            BuiltinAsset::PARTICLE_VEG_CROWN_SHADER, "default-shaders/veg_crown_particle.vert", "default-shaders/veg_crown.frag"
        );
        AssetRef<ShaderAsset> particleVegCrownShadowShader = handler->createAsset<ShaderAsset>(
            BuiltinAsset::PARTICLE_VEG_CROWN_SHADOW_SHADER, "default-shaders/veg_crown_shadow_particle.vert",
            "default-shaders/veg_crown_shadow.frag"
        );
        AssetRef<ShaderAsset> particleVegGrassShader = handler->createAsset<ShaderAsset>(
            BuiltinAsset::PARTICLE_VEG_GRASS_SHADER, "default-shaders/veg_grass_particle.vert", "default-shaders/veg_grass.frag"
        );
        defaultLitShader->setParticleVariant(particleLitShader.asBaseAsset());
        defaultPbrShader->setParticleVariant(particlePbrShader.asBaseAsset());
        vegCrownShader->setParticleVariant(particleVegCrownShader.asBaseAsset());
        particleVegCrownShader->setShadowVariant(particleVegCrownShadowShader.asBaseAsset());
        vegGrassShader->setParticleVariant(particleVegGrassShader.asBaseAsset());
        sceneShaders().add(
            particleLitShader, "default-shaders/default_lit_particle.vert.hlsl", "default-shaders/default_lit.frag.hlsl"
        );
        sceneShaders().add(
            particlePbrShader, "default-shaders/default_lit_particle.vert.hlsl", "default-shaders/default_pbr.frag.hlsl"
        );
        sceneShaders().add(
            particleVegCrownShader, "default-shaders/veg_crown_particle.vert.hlsl", "default-shaders/veg_crown.frag.hlsl"
        );
        sceneShaders().add(
            particleVegGrassShader, "default-shaders/veg_grass_particle.vert.hlsl", "default-shaders/veg_grass.frag.hlsl"
        );
        shadowDepthParticleShader = handler->createAsset<ShaderAsset>(
            BuiltinAsset::SHADOW_DEPTH_PARTICLE_SHADER, "default-shaders/shadow_depth_particle.vert",
            "default-shaders/shadow_depth.frag"
        );
        shadowDepthParticleMaskedShader = handler->createAsset<ShaderAsset>(
            BuiltinAsset::SHADOW_DEPTH_PARTICLE_MASKED_SHADER, "default-shaders/shadow_depth_particle.vert",
            "default-shaders/shadow_depth_masked.frag"
        );
    }

    // The ids are named (BuiltinAsset): the sections below depend on each other only through
    // what they create — a placeholder texture, the lit field set — not through their order in
    // a count. The scene shaders are the ones that read the feature blocks of a frame
    // (ShaderFeatures.hpp): a project compiles them with its feature set and reloads them in
    // place; the order of the shader templates is the order of the picker of the editor.
    void initStaticResources() {
        AssetHandler *handler = GameContext::getAssetHandler();
        generalVertexLayout = Miren::createVertexLayout(Vertex::createBufferLayoutData());
        createPlaceholderTextures(handler);
        createSky(handler);
        createMaterialTemplates(handler);
        createToolPasses(handler);
        createPostprocessing(handler);
        createPrimitives(handler);
        createInstancing(handler);
        createShadowDepth(handler);
        createVegetation(handler);
        createParticleVariants(handler);
        // The built-in assets of the modules — after the core's: they use its placeholders and
        // templates. A module that arrives later (the plugins of a project) is initialized at once.
        Extensions &extensions = GameContext::getExtensions();
        for (const ResourceProvider &provider : extensions.resourceProviders.providers()) {
            provider.init(*handler);
        }
        extensions.resourceProviders.setLive(handler);
    }

    namespace {

        struct DeclaredField {
            std::string type;
            std::string name;
        };

        // The members a field include declares, in their order (`float4 name;`), with the
        // includes it names read in place.
        bool readDeclaredFields(const path_t &includeRoot, const std::string &fileName, std::vector<DeclaredField> &fields) {
            std::ifstream file(includeRoot / fileName);
            if (!file.is_open()) { return false; }
            std::string line;
            while (std::getline(file, line)) {
                const size_t comment = line.find("//");
                if (comment != std::string::npos) { line.erase(comment); }
                std::istringstream words(line);
                std::string first;
                std::string second;
                words >> first >> second;
                if (first == "#include" && second.size() > 2) {
                    if (!readDeclaredFields(includeRoot, second.substr(1, second.size() - 2), fields)) { return false; }
                    continue;
                }
                if (second.empty() || second.back() != ';') { continue; }
                second.pop_back();
                fields.push_back({first, second});
            }
            return true;
        }

        // The HLSL type of a field in the block; a texture is not in it.
        const char *blockTypeOf(MaterialFieldType type) {
            switch (type) {
                case MaterialFieldType::FLOAT: return "float";
                case MaterialFieldType::UINT: return "uint";
                case MaterialFieldType::VEC4:
                case MaterialFieldType::COLOR: return "float4";
                default: return nullptr;
            }
        }

    } // namespace

    std::string checkTemplateFields(const path_t &includeRoot) {
        struct Template {
            const char *include;
            const MaterialAsset *material;
        };
        const Template templates[] = {
            {"panda/fields/lit.hlsli", defaultLitMaterial.get()},
            {"panda/fields/veg_crown.hlsli", vegCrownMaterial.get()},
            {"panda/fields/veg_grass.hlsli", vegGrassMaterial.get()},
        };
        for (const Template &entry : templates) {
            const std::string where = std::string("Shader include ") + entry.include;
            if (entry.material == nullptr) { return where + ": its template material is not created yet"; }
            std::vector<DeclaredField> declared;
            if (!readDeclaredFields(includeRoot, entry.include, declared)) { return where + " cannot be read"; }
            size_t index = 0;
            for (const MaterialField &field : entry.material->getData().inputs) {
                const char *type = blockTypeOf(field.type);
                if (type == nullptr) { continue; }
                if (index >= declared.size() || declared[index].name != field.name || declared[index].type != type) {
                    const std::string found =
                        index < declared.size() ? declared[index].type + " " + declared[index].name : "nothing";
                    return where + " does not match its template material (StaticResources.cpp): field " +
                           std::to_string(index + 1) + " is " + type + " " + field.name + " in the template and " + found +
                           " in the include. The block is bound as bytes: the two lists hold the same fields in the same order";
                }
                index++;
            }
            if (index < declared.size()) {
                return where + " declares " + declared[index].type + " " + declared[index].name +
                       ", which its template material (StaticResources.cpp) does not have";
            }
        }
        return {};
    }

    AssetRef<RuntimeMeshAsset> primitiveMeshOf(PrimitiveMeshKind kind) {
        switch (kind) {
            case PrimitiveMeshKind::Cube: return cubeMesh;
            case PrimitiveMeshKind::Sphere: return sphereMesh;
            case PrimitiveMeshKind::Capsule: return capsuleMesh;
            case PrimitiveMeshKind::Plane: return planeMesh;
            case PrimitiveMeshKind::Cylinder: return cylinderMesh;
        }
        return {};
    }

    void deinitStaticResources() {
        Extensions &extensions = GameContext::getExtensions();
        extensions.resourceProviders.setLive(nullptr);
        for (const ResourceProvider &provider : extensions.resourceProviders.providers()) {
            provider.release();
        }
        extensions.shaderTemplates.clear(); // template carriers and layout programs are the assets above
        extensions.sceneShaders.clear();
        extensions.meshLayouts.clear();
        shadowFallbackTexture = {};
        occlusionFallbackTexture = {};
        shadowDepthShader = {};
        shadowDepthMaskedShader = {};
        shadowDepthInstancedShader = {};
        shadowDepthInstancedMaskedShader = {};
        shadowDepthParticleShader = {};
        shadowDepthParticleMaskedShader = {};
        vegCrownShader = {};
        instancedVegCrownShader = {};
        vegCrownShadowShader = {};
        instancedVegCrownShadowShader = {};
        vegGrassShader = {};
        instancedVegGrassShader = {};
        vegGrassMaterial = {};
        vegCrownMaterial = {};
        studioSkyTexture.reset();
        defaultSkyMesh.reset();
        defaultSkyMaterial.reset();
        whiteTexture.reset();
        blackTexture.reset();
        flatNormalTexture.reset();
        defaultUnlitShader.reset();
        defaultUnlitMaterial.reset();
        defaultLitShader.reset();
        defaultLitMaterial.reset();
        defaultPbrShader.reset();
        tonemapShader.reset();
        tonemapMaterial.reset();
        exposureMeasureShader.reset();
        exposureReduceShader.reset();
        exposureAdaptShader.reset();
        exposureApplyShader.reset();
        bloomDownsampleShader.reset();
        bloomUpsampleAddShader.reset();
        bloomApplyShader.reset();
        checkerTexture.reset();
        primitiveMaterial.reset();
        cubeMesh.reset();
        sphereMesh.reset();
        capsuleMesh.reset();
        planeMesh.reset();
        cylinderMesh.reset();
        instancedLitShader.reset();
        instancedLitMaterial.reset();
        transparentTexture.reset();
        instancedPbrShader.reset();
        floraImposterNormalShader.reset();
        floraImposterNormalSolidShader.reset();
        floraImposterNormalCrownShader.reset();
        floraBillboardShader.reset();
        floraBillboardShadowShader.reset();
        floraBillboardMesh.reset();
        floraBillboardMaterial.reset();
        selectedGeometryMaterial.reset();
        idsMaterial.reset();
        Miren::deleteVertexLayout(generalVertexLayout);
        Miren::deleteVertexLayout(instanceMat4Layout);
        Miren::deleteVertexLayout(instanceMat4IdLayout);
        Miren::deleteVertexLayout(floraBillboardVertexLayout);
    }

    AssetRef<TextureAsset> studioSkyTexture;
    AssetRef<RuntimeMeshAsset> defaultSkyMesh;
    AssetRef<MaterialAsset> defaultSkyMaterial;
    AssetRef<TextureAsset> whiteTexture;
    AssetRef<TextureAsset> blackTexture;
    AssetRef<TextureAsset> flatNormalTexture;
    AssetRef<ShaderAsset> defaultUnlitShader;
    AssetRef<MaterialAsset> defaultUnlitMaterial;
    AssetRef<ShaderAsset> defaultLitShader;
    AssetRef<MaterialAsset> defaultLitMaterial;
    AssetRef<ShaderAsset> defaultPbrShader;
    AssetRef<ShaderAsset> tonemapShader;
    AssetRef<MaterialAsset> tonemapMaterial;
    AssetRef<ShaderAsset> exposureMeasureShader;
    AssetRef<ShaderAsset> exposureReduceShader;
    AssetRef<ShaderAsset> exposureAdaptShader;
    AssetRef<ShaderAsset> exposureApplyShader;
    AssetRef<ShaderAsset> bloomDownsampleShader;
    AssetRef<ShaderAsset> bloomUpsampleAddShader;
    AssetRef<ShaderAsset> bloomApplyShader;
    AssetRef<MaterialAsset> selectedGeometryMaterial;
    AssetRef<MaterialAsset> idsMaterial;
    AssetRef<TextureAsset> checkerTexture;
    AssetRef<MaterialAsset> primitiveMaterial;
    AssetRef<RuntimeMeshAsset> cubeMesh;
    AssetRef<RuntimeMeshAsset> sphereMesh;
    AssetRef<RuntimeMeshAsset> capsuleMesh;
    AssetRef<RuntimeMeshAsset> planeMesh;
    AssetRef<RuntimeMeshAsset> cylinderMesh;
    AssetRef<ShaderAsset> instancedLitShader;
    AssetRef<MaterialAsset> instancedLitMaterial;
    AssetRef<TextureAsset> transparentTexture;
    AssetRef<ShaderAsset> instancedPbrShader;
    AssetRef<ShaderAsset> floraImposterNormalShader;
    AssetRef<ShaderAsset> floraImposterNormalSolidShader;
    AssetRef<ShaderAsset> floraImposterNormalCrownShader;
    AssetRef<ShaderAsset> floraBillboardShader;
    AssetRef<ShaderAsset> floraBillboardShadowShader;
    AssetRef<RuntimeMeshAsset> floraBillboardMesh;
    AssetRef<MaterialAsset> floraBillboardMaterial;
    AssetRef<ShaderAsset> vegCrownShader;
    AssetRef<ShaderAsset> instancedVegCrownShader;
    AssetRef<ShaderAsset> vegCrownShadowShader;
    AssetRef<ShaderAsset> instancedVegCrownShadowShader;
    AssetRef<MaterialAsset> vegCrownMaterial;
    AssetRef<ShaderAsset> vegGrassShader;
    AssetRef<ShaderAsset> instancedVegGrassShader;
    AssetRef<MaterialAsset> vegGrassMaterial;
    Miren::VertexLayoutHandle floraBillboardVertexLayout{MIREN_INVALID_HANDLE};
    Miren::VertexLayoutHandle generalVertexLayout;
    Miren::VertexLayoutHandle instanceMat4Layout;
    Miren::VertexLayoutHandle instanceMat4IdLayout;
    AssetRef<ShaderAsset> shadowDepthShader;
    AssetRef<ShaderAsset> shadowDepthMaskedShader;
    AssetRef<ShaderAsset> shadowDepthInstancedShader;
    AssetRef<ShaderAsset> shadowDepthInstancedMaskedShader;
    AssetRef<ShaderAsset> shadowDepthParticleShader;
    AssetRef<ShaderAsset> shadowDepthParticleMaskedShader;
    AssetRef<TextureAsset> shadowFallbackTexture;
    AssetRef<TextureAsset> occlusionFallbackTexture;

} // namespace StaticResources

} // namespace Panda
