#include "Panda/Renderer/FloraImposter.hpp"

#include "Panda/Assets/Base/AssetHandler.hpp"
#include "Panda/Assets/MaterialSystemValues.hpp"
#include "Panda/Assets/StaticResources.hpp"
#include "Panda/GameLogic/GameContext.hpp"
#include <Foundation/GraphicsAPI.hpp>
#include "Panda/Renderer/SceneBlocks.hpp"
#include "Panda/Renderer/SceneSeason.hpp"
#include "Panda/Renderer/ShaderInterface/ShaderBlocks.hpp"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

namespace Panda {

namespace {

    // The frame of a view angle: an ortho camera from the angle k·(2π/TILES) around Y, the coverage
    // is the rotating AABB (in width — the radius of the XZ diagonal: any view angle fits into the
    // same frame).
    struct BakeFrame {
        glm::mat4 viewProj;
        float halfWidth;
        float halfHeight;
        glm::vec3 toViewer; // unit direction from the mesh axis to the camera of the view angle
    };

    // The coverage radius around the VERTICAL AXIS OF THE MESH (x=0, z=0): the bake and the
    // billboard must share one axis. The billboard centers the quad on the instance origin — if
    // the bake rotates around the AABB center (for an asymmetric crown it is offset from the
    // trunk), the trunk slides off the tile center in its own way in every view angle, and on a
    // tile switch the tree "jumps" sideways.
    float axisRadiusXZ(const glm::vec3 &boundsMin, const glm::vec3 &boundsMax) {
        const float maxAbsX = glm::max(std::abs(boundsMin.x), std::abs(boundsMax.x));
        const float maxAbsZ = glm::max(std::abs(boundsMin.z), std::abs(boundsMax.z));
        return std::sqrt(maxAbsX * maxAbsX + maxAbsZ * maxAbsZ);
    }

    BakeFrame makeBakeFrame(const glm::vec3 &boundsMin, const glm::vec3 &boundsMax, int tile) {
        const glm::vec3 size = boundsMax - boundsMin;
        const float centerY = (boundsMin.y + boundsMax.y) * 0.5f;
        BakeFrame frame;
        frame.halfWidth = axisRadiusXZ(boundsMin, boundsMax) * 1.02f + 0.01f;
        frame.halfHeight = size.y * 0.5f; // vertically the frame = exactly [minY..maxY]
        const float angle =
            static_cast<float>(tile) * glm::two_pi<float>() / FloraImposter::TILES;
        const float distance = frame.halfWidth * 2.f + 1.f;
        const glm::vec3 target(0.f, centerY, 0.f);
        frame.toViewer = glm::vec3(cosf(angle), 0.f, sinf(angle));
        const glm::vec3 eye = target + frame.toViewer * distance;
        const glm::mat4 view = glm::lookAt(eye, target, glm::vec3(0.f, 1.f, 0.f));
        // Precisely orthoZO: NDC depth [0..1]. On Metal the GL variant of ortho ([-1..1]) loses
        // the whole near half of the volume to clipping — the ortho depth is linear, and from the
        // view angles where a part of the mesh is closer than the AABB center, that part was cut
        // out as a whole (the scene perspective is forgiven the same thing: there only
        // [near..2near] goes negative).
        // In GL the depth [0..1] is a valid subregion of the clip volume, it works as is.
        // The frame vertical follows the target convention: GL writes NDC y=+1 into the last
        // row of the texture, Metal/D3D — into row zero; the top/bottom flip aligns
        // the atlas contents between the backends (the billboard UVs are common, v=0 is the top).
        // The winding is inverted by the flip — the bake draws without culling, it is harmless.
        const float bottom = Foundation::ACTIVE_GRAPHICS_TRAITS.originBottomLeft
                                 ? frame.halfHeight
                                 : -frame.halfHeight;
        const glm::mat4 projection = glm::orthoZO(
            -frame.halfWidth, frame.halfWidth, bottom, -bottom, 0.01f,
            distance + frame.halfWidth * 2.f
        );
        frame.viewProj = projection * view;
        return frame;
    }

    Miren::TextureCreate atlasTextureCreate(Miren::TextureFormat format, int tileSize) {
        Miren::TextureCreate create;
        create.m_width = tileSize * FloraImposter::TILES;
        create.m_height = tileSize;
        create.m_format = format;
        // The mips are cut off at level 4: minification in the distance without noise, while the
        // bilinear bleeding of neighboring tiles at the edges stays narrow.
        // The chain is built by generateTextureMipmaps after the last view angle of the bake;
        // the premultiplied color is averaged in the mips correctly by construction.
        create.m_numMips = 4;
        create.m_minFiltering = Miren::LINEAR_MIPMAP_LINEAR;
        create.m_magFiltering = Miren::LINEAR;
        create.m_wrap = Miren::CLAMP;
        return create;
    }

    // The depth targets of the bake have no mips (a trimmed copy of atlasTextureCreate).
    Miren::TextureCreate atlasDepthCreate(int tileSize) {
        Miren::TextureCreate create;
        create.m_width = tileSize * FloraImposter::TILES;
        create.m_height = tileSize;
        create.m_format = Miren::TextureFormat::DEPTH24STENCIL8;
        create.m_wrap = Miren::CLAMP;
        return create;
    }

    // The material of a part as the model resolves it; without one — the default lit.
    AssetRef<MaterialAsset> partMaterial(const InstancedModel::Draw &draw) {
        return draw.material.isValid() ? draw.material : StaticResources::defaultLitMaterial;
    }

} // namespace

FloraImposter::~FloraImposter() {
    for (auto &entry : m_entries) { releaseBakeResources(*entry); }
    // The atlases are assets: the cascade cleanup frees them when the refs of the entries die.
}

void FloraImposter::View::applyTo(MaterialAsset &billboard) const {
    billboard.setRuntimeField("imposterColorTexture", colorAtlas.asBaseAsset());
    billboard.setRuntimeField("imposterNormalTexture", normalAtlas.asBaseAsset());
    billboard.setRuntimeField("sizeParams", Vec4(width, height, minY, static_cast<float>(TILES)));
    billboard.setRuntimeField("surfaceParams", Vec4(crownMetallic, crownRoughness, crownTranslucency, 0.f));
    billboard.setRuntimeField("crownCenter", Vec4(crown.center.x, crown.center.y, crown.center.z, 0.f));
    billboard.setRuntimeField("crownShape", Vec4(crown.radius, crown.halfHeight, crown.density, 0.f));
}

FloraImposter::View FloraImposter::ensure(AssetRef<ImportedMeshAsset> mesh, AssetRef<MaterialAsset> overrideMaterial) {
    return ensure(InstancedModel::ofMesh(mesh.asBaseAsset(), overrideMaterial.asBaseAsset()));
}

FloraImposter::View FloraImposter::ensure(const InstancedModel &model) {
    View view;
    if (model.empty()) { return view; }

    // The materials belong to the meshes themselves (a slot of an imported mesh may get another
    // one); their snapshot is part of the cache key: a change = a new atlas.
    std::vector<AssetId> materialIds;
    materialIds.reserve(model.parts().size());
    for (const InstancedModel::Part &part : model.parts()) {
        InstancedModel::Draw draw;
        InstancedModel::resolve(part, draw);
        materialIds.push_back(draw.material.getId());
    }

    Entry *entry = nullptr;
    for (auto &candidate : m_entries) {
        if (candidate->stamp == model.stamp() && candidate->materialIds == materialIds) {
            entry = candidate.get();
            break;
        }
    }
    if (entry == nullptr) {
        auto created = std::make_unique<Entry>();
        created->stamp = model.stamp();
        created->materialIds = std::move(materialIds);
        created->model = model;
        // The atlas frame must match the billboard quad: the bounds of the same model that
        // built the instances, about its origin.
        if (!model.bounds(created->boundsMin, created->boundsMax)) {
            created->boundsMin = glm::vec3(-0.5f, 0.f, -0.5f);
            created->boundsMax = glm::vec3(0.5f, 1.f, 0.5f);
        }
        // The crown surface comes from the vegCrown material of the model (the first part that
        // has one): the billboard repeats the Cook-Torrance of the mesh crown (surfaceParams of
        // the billboard). Its seasons say when the atlas has to be baked again.
        for (const InstancedModel::Part &part : model.parts()) {
            InstancedModel::Draw draw;
            InstancedModel::resolve(part, draw);
            MaterialAsset *material = draw.material.get();
            if (material == nullptr) { continue; }
            if (material->getShaderAsset()->getMirenHandle().id != StaticResources::vegCrownShader->getMirenHandle().id) {
                continue;
            }
            created->crownMetallic = material->getFloatFieldValue("metallicFactor", 0.f);
            created->crownRoughness = material->getFloatFieldValue("roughnessFactor", 1.f);
            created->crownTranslucency = material->getFloatFieldValue("translucency", 0.f);
            Entry::Season &season = created->season;
            season.seasonal = material->getUIntFieldValue("seasonal", 0) != 0;
            season.leafOutStart = material->getFloatFieldValue("seasonLeafOutStart", 0.f);
            season.leafOutEnd = material->getFloatFieldValue("seasonLeafOutEnd", 0.f);
            season.turnStart = material->getFloatFieldValue("seasonTurnStart", 0.f);
            season.turnEnd = material->getFloatFieldValue("seasonTurnEnd", 0.f);
            season.turnLength = material->getFloatFieldValue("seasonTurnLength", 0.f);
            season.holdA = material->getFloatFieldValue("seasonHoldA", 0.f);
            season.holdB = material->getFloatFieldValue("seasonHoldB", 0.f);
            season.holdSpread = material->getFloatFieldValue("seasonHoldSpread", 0.f);
            break;
        }
        created->crown = FloraCrown::of(model);
        created->seasonLook = seasonLookOf(*created, SceneSeason::yearPhase());
        beginBake(*created);
        m_entries.push_back(std::move(created));
        entry = m_entries.back().get();
    } else if (!entry->baking) {
        // Another time of the year, another crown: the atlas is baked again, and the billboards
        // keep the one they have until it is whole.
        const int look = seasonLookOf(*entry, SceneSeason::yearPhase());
        if (look != entry->seasonLook) {
            entry->seasonLook = look;
            beginBake(*entry);
        }
    }

    view.colorAtlas = entry->colorAtlas;
    view.normalAtlas = entry->normalAtlas;
    const glm::vec3 size = entry->boundsMax - entry->boundsMin;
    view.width = axisRadiusXZ(entry->boundsMin, entry->boundsMax) * 2.02f + 0.02f;
    view.height = size.y;
    view.minY = entry->boundsMin.y;
    view.crownMetallic = entry->crownMetallic;
    view.crownRoughness = entry->crownRoughness;
    view.crownTranslucency = entry->crownTranslucency;
    view.crown = entry->crown;
    view.ready = entry->colorAtlas.isValid();
    return view;
}

int FloraImposter::seasonLookOf(const Entry &entry, float year) {
    const Entry::Season &season = entry.season;
    if (!season.seasonal) { return 0; } // an evergreen, or no seasons at all
    // The same reading of the fields as panda/season.hlsli, for a tree with no lot of its own
    // (the bake mutes the spread between trees). Summer — every leaf open, none turning — and
    // the bare crown are one look each; between them the year goes in steps.
    constexpr int SUMMER_LOOK = -1;
    constexpr int BARE_LOOK = -2;
    constexpr float STEPS_PER_YEAR = 64.f;
    if (year >= season.leafOutEnd && year < season.turnStart) { return SUMMER_LOOK; }
    const float longestHold = glm::max(glm::max(season.holdA, season.holdB), 0.f) * (1.f + std::abs(season.holdSpread));
    const float lastFall = season.turnEnd + glm::max(season.turnLength, 1.0e-4f) + longestHold;
    if (year >= lastFall || (year < season.leafOutStart && year + 1.f >= lastFall)) { return BARE_LOOK; }
    return static_cast<int>(year * STEPS_PER_YEAR);
}

void FloraImposter::beginBake(Entry &entry) {
    // The atlas is in the HDR format of the scene: the color is baked in linear light
    // (ambient=1 → albedo).
    AssetHandler *handler = GameContext::getAssetHandler();
    entry.bakeColorAtlas = handler->createRuntimeAsset<TextureAsset>(
        atlasTextureCreate(Miren::TextureFormat::RGBA16F, COLOR_TILE_SIZE)
    );
    entry.bakeNormalAtlas = handler->createRuntimeAsset<TextureAsset>(
        atlasTextureCreate(Miren::TextureFormat::RGBA8, NORMAL_TILE_SIZE)
    );
    entry.colorDepth = Miren::createTexture(atlasDepthCreate(COLOR_TILE_SIZE));
    entry.normalDepth = Miren::createTexture(atlasDepthCreate(NORMAL_TILE_SIZE));
    Miren::FrameBufferAttachment colorAttachments[] = {entry.bakeColorAtlas->getMirenHandle(), entry.colorDepth};
    Miren::FrameBufferSpecification colorSpec(colorAttachments, 2);
    entry.colorFb = Miren::createFrameBuffer(colorSpec);
    Miren::FrameBufferAttachment normalAttachments[] = {entry.bakeNormalAtlas->getMirenHandle(), entry.normalDepth};
    Miren::FrameBufferSpecification normalSpec(normalAttachments, 2);
    entry.normalFb = Miren::createFrameBuffer(normalSpec);
    entry.bakedTiles = 0;
    entry.baking = true;
}

void FloraImposter::processBaking() {
    for (auto &entry : m_entries) {
        if (!entry->baking) { continue; }
        if (entry->bakedTiles >= TILES) {
            // The mips were built after the frame of the last view angle: the targets are whole
            // atlases now, and the ones before them go with their last reference.
            entry->colorAtlas = std::move(entry->bakeColorAtlas);
            entry->normalAtlas = std::move(entry->bakeNormalAtlas);
            entry->bakeColorAtlas = {};
            entry->bakeNormalAtlas = {};
            entry->baking = false;
            continue;
        }
        bakeTile(*entry, entry->bakedTiles);
        entry->bakedTiles++;
        if (entry->bakedTiles >= TILES) {
            releaseBakeResources(*entry);
            // The mip chains are built from the finished mip 0: the command is executed after
            // this frame is rendered (the last view angle is already in the target).
            Miren::generateTextureMipmaps(entry->bakeColorAtlas->getMirenHandle());
            Miren::generateTextureMipmaps(entry->bakeNormalAtlas->getMirenHandle());
        }
        return; // one view angle per frame
    }
}

void FloraImposter::bakeTile(Entry &entry, int tile) {
    const BakeFrame frame = makeBakeFrame(entry.boundsMin, entry.boundsMax, tile);
    const Miren::Rect colorRect(
        tile * COLOR_TILE_SIZE, 0, COLOR_TILE_SIZE, COLOR_TILE_SIZE
    );
    const Miren::Rect normalRect(
        tile * NORMAL_TILE_SIZE, 0, NORMAL_TILE_SIZE, NORMAL_TILE_SIZE
    );

    // The first view angle of the pass clears the whole atlas (Metal: a clear = the loadAction of
    // the whole target); the subsequent ones draw their tiles on top. The atlases are read when
    // every tile is in them, so the two passes may run anywhere in the frame.
    const Miren::ViewId colorView = Miren::addView({
        .frameBuffer = entry.colorFb,
        .viewport = colorRect,
        .clearsColor = tile == 0,
        .clearsDepth = tile == 0,
        .clearColor = 0x00000000,
    });
    const Miren::ViewId normalView = Miren::addView({
        .frameBuffer = entry.normalFb,
        .viewport = normalRect,
        .clearsColor = tile == 0,
        .clearsDepth = tile == 0,
        .clearColor = 0x00000000,
    });

    // Bake lighting: pure ambient — the pbr/lit fragment shader returns ~albedo (the light is
    // applied by the billboard shader using the baked normal; otherwise the lighting would be
    // doubled).
    WorldLightingData bakeLighting;
    bakeLighting.ambientColor = Color(1.f, 1.f, 1.f, 1.f);
    bakeLighting.ambientIntensity = 1.f;
    bakeLighting.directionalLight = {};
    bakeLighting.pointLightCount = 0;
    // The system texture slots of the color pass get placeholders (a bake without shadows); the
    // normal pass reads the blocks alone (the crown vertex shader — the wind).
    SceneBlocks bakeScene;
    bakeScene.assemble(bakeLighting);
    bakeScene.bind(colorView);
    bakeScene.bindBlocks(normalView);
    for (const InstancedModel::Part &part : entry.model.parts()) {
        InstancedModel::Draw primitive;
        if (!InstancedModel::resolve(part, primitive)) { continue; } // its mesh is gone: the tile is baked without it
        AssetRef<MaterialAsset> material = partMaterial(primitive);
        // A mesh of the model stands at its place in it.
        const DrawUbo vertUbo = DrawUbo::of(
            frame.viewProj, entry.model.places()[part.place], primitive.boundsMin, primitive.boundsMax, primitive.bounded
        );

        // The view fade of the foliage is muted for the duration of the bake: the dither of the
        // edge-on cards would bake holes into the atlas forever — each of the 8 ortho view
        // angles catches its own "edges", and the billboard systematically lost foliage. The
        // wind is muted for the same reason: the atlas would bake in a random phase forever —
        // the drift of the cards and the tilt of the leaves at the moment of the bake.
        // Each muted field is put back as it was — its value, and whether the value is the
        // material's own or its parent's.
        const MaterialField savedViewFade = material->getField("viewFade");
        const bool muteViewFade = material->getFloatFieldValue("viewFade", 0.f) != 0.f;
        if (muteViewFade) { material->setFieldValue("viewFade", 0.f); }
        // The wind strength is a SYSTEM field (the value is set by SceneWind, editing the
        // material field is powerless): the registry itself is muted for the two submits of
        // the bake.
        const MaterialFieldValue *systemWind = MaterialSystemValues::find("windStrength");
        const float savedWind =
            systemWind && std::holds_alternative<float>(*systemWind)
                ? std::get<float>(*systemWind)
                : 0.f;
        if (savedWind != 0.f) { MaterialSystemValues::set("windStrength", 0.f); }
        // So is the spread of the season between trees: the atlas is the tree of the year of
        // the scene, not the one whose lot the origin happens to draw.
        const MaterialField savedTreeSpread = material->getField("seasonTreeSpread");
        const bool muteTreeSpread = material->getFloatFieldValue("seasonTreeSpread", 0.f) != 0.f;
        if (muteTreeSpread) { material->setFieldValue("seasonTreeSpread", 0.f); }
        // And the light a leaf passes on from behind it: under the even light of the bake it
        // would go into the atlas as a brighter, warmer leaf, and the billboard — which adds
        // that light itself — would be lighter than the mesh by the share of the translucency.
        const MaterialField savedTranslucency = material->getField("translucency");
        const bool muteTranslucency = material->getFloatFieldValue("translucency", 0.f) != 0.f;
        if (muteTranslucency) { material->setFieldValue("translucency", 0.f); }

        // Color: the primitive's material as is (textures/cutoff/fields), ambient light.
        Miren::ProgramHandle colorShader = material->getShaderAsset()->getMirenHandle();
        Miren::setState(MIREN_STATE_DEPTH_TEST); // no culling — the foliage is double-sided
        material->bindFields();
        bindBlock(vertUbo);
        Miren::setVertexBuffer(primitive.vertexBuffer);
        Miren::setIndexBuffer(primitive.indexBuffer, 0, primitive.indicesCount);
        Miren::submit(colorView, colorShader);

        // Normals. A veg_crown crown has its own pass: the normal of EVERY leaf (the normal
        // tile through the card basis, the plane faces the camera of the view angle) — the same
        // one the mesh is lit with in the scene; the pbr pass wrote the vertex normal (the crown
        // ellipsoid), and the billboard in the distance was a smooth ball next to the variegated
        // foliage. The other PBR templates — a cutout by the layout fields (veg_grass: the
        // prefix = pbr, the texture alpha cuts the silhouette like MASK); the rest — solid.
        // The template is determined by the Miren program: the template asset id of the
        // materials generated by the import does not match StaticResources, the program is
        // the same.
        const bool crownTemplate =
            colorShader.id == StaticResources::vegCrownShader->getMirenHandle().id;
        const bool grassTemplate =
            colorShader.id == StaticResources::vegGrassShader->getMirenHandle().id;
        const bool pbrTemplate =
            grassTemplate ||
            colorShader.id == StaticResources::defaultPbrShader->getMirenHandle().id ||
            colorShader.id == StaticResources::instancedPbrShader->getMirenHandle().id;
        AssetRef<ShaderAsset> normalShaderAsset =
            crownTemplate ? StaticResources::floraImposterNormalCrownShader
            : pbrTemplate ? StaticResources::floraImposterNormalShader
                          : StaticResources::floraImposterNormalSolidShader;
        Miren::ProgramHandle normalShader = normalShaderAsset->getMirenHandle();
        Miren::setState(MIREN_STATE_DEPTH_TEST);
        // The back-face flip in the pbr pass is the default_pbr convention (it flips in the
        // scene as well). The grass does NOT flip the normal (the volume normal of the field —
        // the decision is made), while its cards are double-sided and half of them face the
        // bake camera of the view angle with the back side: with the flip the normals went
        // into the atlas inverted — the billboard was darker than the mesh.
        // doubleSided is muted for the pass (it is the only one that reads the field — the
        // flip gets disabled).
        const MaterialField savedDoubleSided = material->getField("doubleSided");
        const bool suppressDoubleSided = grassTemplate && material->isDoubleSided();
        if (suppressDoubleSided) { material->setFieldValue("doubleSided", 0u); }
        if (crownTemplate || pbrTemplate) { material->bindFields(); }
        if (crownTemplate) {
            // The direction to the camera of the view angle is one per tile (an ortho camera):
            // the card plane turns towards the viewer, as towards the camera in the scene.
            const float toViewer[4] = {
                frame.toViewer.x, frame.toViewer.y, frame.toViewer.z, 0.f
            };
            Miren::addInputUniformBuffer("IMPOSTER_BAKE", toViewer, sizeof(toViewer));
        }
        bindBlock(vertUbo);
        Miren::setVertexBuffer(primitive.vertexBuffer);
        Miren::setIndexBuffer(primitive.indexBuffer, 0, primitive.indicesCount);
        Miren::submit(normalView, normalShader);

        if (suppressDoubleSided) { material->restoreField(savedDoubleSided); }
        if (muteViewFade) { material->restoreField(savedViewFade); }
        if (savedWind != 0.f) { MaterialSystemValues::set("windStrength", savedWind); }
        if (muteTreeSpread) { material->restoreField(savedTreeSpread); }
        if (muteTranslucency) { material->restoreField(savedTranslucency); }
    }
}

void FloraImposter::releaseBakeResources(Entry &entry) {
    if (entry.colorFb.isValid()) { Miren::deleteFrameBuffer(entry.colorFb); }
    if (entry.normalFb.isValid()) { Miren::deleteFrameBuffer(entry.normalFb); }
    if (entry.colorDepth.isValid()) { Miren::deleteTexture(entry.colorDepth); }
    if (entry.normalDepth.isValid()) { Miren::deleteTexture(entry.normalDepth); }
    entry.colorFb = Miren::FrameBufferHandle();
    entry.normalFb = Miren::FrameBufferHandle();
    entry.colorDepth = Miren::TextureHandle();
    entry.normalDepth = Miren::TextureHandle();
}

} // namespace Panda
