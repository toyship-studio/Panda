#include "Panda/GameLogic/Systems/RenderSystem.hpp"

#include "Panda/Renderer/Renderer2D.hpp"
#include "Panda/Renderer/Renderer3D.hpp"

#include <algorithm>
#include <cstring>
#include <tuple>

#include "Panda/Assets/StaticResources.hpp"
#include "Panda/Base/ColorSpace.hpp"
#include "Panda/GameLogic/World.hpp"
#include "Panda/Math/Math.hpp"

#include <Foundation/Profile.hpp>
#include <Miren/Miren.hpp>

namespace Panda::RenderSystem {

namespace {

    // The mesh and the material of an item, as an instanced draw takes them.
    InstancedModel::Part partOf(const MeshList::Item &item) {
        InstancedModel::Part part;
        part.material = item.material;
        part.mesh = item.mesh;
        part.imported = item.imported;
        part.submeshIndex = item.submeshIndex;
        part.primitiveIndex = item.primitiveIndex;
        return part;
    }

    // An item is drawn together with the others of its kind when its material's shader draws
    // instances the same way (it has an instanced variant) and its mesh has the common vertex:
    // the instanced depth and picking programs know only that one.
    bool drawnTogether(const MeshList::Item &item) {
        if (item.blended) { return false; }
        InstancedModel::Draw draw;
        if (!InstancedModel::resolve(partOf(item), draw)) { return false; }
        if (draw.vertexLayout.id != StaticResources::generalVertexLayout.id) { return false; }
        // No material: the default lit one, as the draw takes it.
        MaterialAsset *material = draw.material.get() != nullptr ? draw.material.get()
                                                                 : StaticResources::defaultLitMaterial.get();
        ShaderAsset *shader = material != nullptr ? material->getShaderAsset().get() : nullptr;
        return shader != nullptr && shader->hasInstancedVariant();
    }

    // What makes items one kind: the mesh (a runtime one, or a primitive of an imported one) and
    // the material, as drawn this frame.
    using Kind = std::tuple<const void *, const void *, uint32_t, uint32_t, const void *>;

    Kind kindOf(const MeshList::Item &item) {
        return {item.mesh.get(), item.imported.get(), item.submeshIndex, item.primitiveIndex, item.material.get()};
    }

} // namespace

Frustum Frustum::of(const glm::mat4 &m) {
    const auto row = [&m](int i) { return glm::vec4(m[0][i], m[1][i], m[2][i], m[3][i]); };
    Frustum frustum;
    frustum.planes[0] = row(3) + row(0); // left
    frustum.planes[1] = row(3) - row(0); // right
    frustum.planes[2] = row(3) + row(1); // bottom
    frustum.planes[3] = row(3) - row(1); // top
    frustum.planes[4] = row(3) - row(2); // far
    frustum.count = 5;
    return frustum;
}

void Frustum::narrow(const std::vector<glm::vec4> &more) {
    for (const glm::vec4 &plane : more) {
        if (count == MAX_PLANES) { return; }
        planes[count++] = plane;
    }
}

bool Frustum::visible(const glm::mat4 &transform, const glm::vec3 &localMin, const glm::vec3 &localMax) const {
    glm::vec3 center, extents;
    Math::transformedBox(transform, localMin, localMax, center, extents);
    for (uint32_t i = 0; i < count; i++) {
        const glm::vec4 &plane = planes[i];
        const glm::vec3 normal(plane);
        const float distance = glm::dot(normal, center) + plane.w;
        const float radius = glm::dot(glm::abs(normal), extents);
        if (distance + radius < 0.f) { return false; }
    }
    return true;
}

AssetRef<MaterialAsset> skyMaterialOf(const SkyComponent &sky) {
    AssetRef<MaterialAsset> material = sky.material.as<MaterialAsset>();
    return material ? material : StaticResources::defaultSkyMaterial;
}

void submitSky(const SkyComponent *sky, Renderer3D &renderer, const glm::mat4 &skyViewProj) {
    if (sky == nullptr) { return; } // no sky: black behind everything
    renderer.submitSky(skyViewProj, skyMaterialOf(*sky));
}

void submitSprites(World &world, Renderer2D &renderer, const Frustum &frustum) {
    auto view = world.getAllEntitiesWith<IdComponent, SpriteRendererComponent, TransformComponent>();
    for (auto entityHandle : view) {
        if (!world.isValidEntt(entityHandle)) { continue; }
        auto &id = view.get<IdComponent>(entityHandle);
        auto &spriteComponent = view.get<SpriteRendererComponent>(entityHandle);
        Renderer2D::RectData rect;
        rect.transform = world.getWorldSpaceTransformMatrix(world.entity(entityHandle));
        if (!frustum.visible(rect.transform, glm::vec3(-0.5f, -0.5f, -0.01f), glm::vec3(0.5f, 0.5f, 0.01f))) {
            continue;
        }
        // The color is authored (sRGB from the color picker): the vertex color goes into the linear
        // pipeline of the shader (the tonemap encodes on output) — it is converted here, like the
        // light and the COLOR fields of materials. It must not be converted in the shader: for
        // layered materials and flora this channel is data.
        rect.color = srgbToLinear(spriteComponent.color);
        if (spriteComponent.material) { rect.material = spriteComponent.material.as<MaterialAsset>(); }
        if (spriteComponent.texture) {
            AssetRef<TextureAsset> texture = spriteComponent.texture.as<TextureAsset>();
            if (texture.get()) { rect.textureOverride = texture; }
        }
        rect.size = {1.f, 1.f};
        rect.id = id.id;
        const int xTileIndex = spriteComponent.index % spriteComponent.cols;
        const int yTileIndex = spriteComponent.index % spriteComponent.rows;
        const float tileWidth = 1.f / spriteComponent.cols;
        const float tileHeight = 1.f / spriteComponent.rows;
        rect.textureCoords = {tileWidth * xTileIndex, tileHeight * yTileIndex, tileWidth, tileHeight};
        renderer.drawRect(rect);
    }
}

void MeshList::collect(World &world) {
    PANDA_PROFILE_SCOPE_N("World: mesh list");
    m_items.clear();
    const auto isBlended = [](const AssetRef<MaterialAsset> &material) { return material && material->isBlended(); };
    {
        auto view = world.getAllEntitiesWith<IdComponent, RuntimeMeshComponent, TransformComponent>();
        for (auto entityHandle : view) {
            if (!world.isValidEntt(entityHandle)) { continue; }
            auto &meshComponent = view.get<RuntimeMeshComponent>(entityHandle);
            if (!meshComponent.runtimeMesh) { continue; }
            Item item;
            item.id = view.get<IdComponent>(entityHandle).id;
            item.transform = world.getWorldSpaceTransformMatrix(world.entity(entityHandle));
            item.mesh = meshComponent.runtimeMesh.as<RuntimeMeshAsset>();
            item.bounded = item.mesh.get() && item.mesh->getLocalBounds(item.boundsMin, item.boundsMax);
            item.material = meshComponent.material.as<MaterialAsset>();
            item.ownMaterial = static_cast<bool>(item.material);
            item.blended = isBlended(item.material);
            m_items.push_back(std::move(item));
        }
        // Greyboxing primitives: a builtin mesh by kind, an empty material = checker.
        auto primitiveView = world.getAllEntitiesWith<IdComponent, PrimitiveMeshComponent, TransformComponent>();
        for (auto entityHandle : primitiveView) {
            if (!world.isValidEntt(entityHandle)) { continue; }
            auto &primitiveComponent = primitiveView.get<PrimitiveMeshComponent>(entityHandle);
            Item item;
            item.mesh = StaticResources::primitiveMeshOf(primitiveComponent.kind);
            if (!item.mesh) { continue; }
            item.id = primitiveView.get<IdComponent>(entityHandle).id;
            item.transform = world.getWorldSpaceTransformMatrix(world.entity(entityHandle));
            item.bounded = item.mesh->getLocalBounds(item.boundsMin, item.boundsMax);
            item.material = primitiveComponent.material.as<MaterialAsset>();
            item.ownMaterial = item.material.get() != nullptr;
            if (!item.ownMaterial) { item.material = StaticResources::primitiveMaterial; }
            item.blended = isBlended(item.material);
            m_items.push_back(std::move(item));
        }
    }
    {
        auto view = world.getAllEntitiesWith<IdComponent, ImportedSubmeshComponent, TransformComponent>();
        for (auto entityHandle : view) {
            if (!world.isValidEntt(entityHandle)) { continue; }
            auto &meshComponent = view.get<ImportedSubmeshComponent>(entityHandle);
            if (!meshComponent.importedMesh) { continue; }
            Item item;
            item.id = view.get<IdComponent>(entityHandle).id;
            item.transform = world.getWorldSpaceTransformMatrix(world.entity(entityHandle));
            item.imported = meshComponent.importedMesh.as<ImportedMeshAsset>();
            item.submeshIndex = meshComponent.submeshIndex;
            item.primitiveIndex = meshComponent.primitiveIndex;
            item.bounded = item.imported.get() &&
                           item.imported->getPrimitiveBounds(
                               item.submeshIndex, item.primitiveIndex, item.boundsMin, item.boundsMax
                           );
            // Material: the component override, otherwise — the slot layout of the mesh itself.
            AssetRef<Asset> slot = meshComponent.material;
            item.ownMaterial = static_cast<bool>(slot);
            if (!slot && item.imported.get()) {
                slot = item.imported->materialForPrimitive(item.submeshIndex, item.primitiveIndex);
            }
            item.material = slot.as<MaterialAsset>();
            item.blended = isBlended(item.material);
            m_items.push_back(std::move(item));
        }
    }
    // The kinds drawn together: the items sorted by kind, a run of two or more is a batch when its
    // kind can be drawn so (all the items of a kind can, or none).
    PANDA_PROFILE_SCOPE_N("World: mesh kinds");
    m_batches.clear();
    m_together.clear();
    m_alone.clear();
    std::vector<std::pair<Kind, uint32_t>> kinds;
    kinds.reserve(m_items.size());
    for (uint32_t index = 0; index < m_items.size(); index++) {
        kinds.emplace_back(kindOf(m_items[index]), index);
    }
    std::sort(kinds.begin(), kinds.end());
    for (size_t first = 0; first < kinds.size();) {
        size_t end = first + 1;
        while (end < kinds.size() && kinds[end].first == kinds[first].first) { end++; }
        const Item &item = m_items[kinds[first].second];
        if (end - first > 1 && drawnTogether(item)) {
            Batch batch;
            batch.part = partOf(item);
            batch.first = static_cast<uint32_t>(m_together.size());
            batch.count = static_cast<uint32_t>(end - first);
            for (size_t i = first; i < end; i++) { m_together.push_back(kinds[i].second); }
            m_batches.push_back(std::move(batch));
        } else {
            for (size_t i = first; i < end; i++) { m_alone.push_back(kinds[i].second); }
        }
        first = end;
    }
    // The ones drawn alone keep the order of the world.
    std::sort(m_alone.begin(), m_alone.end());
}

bool MeshList::bounds(glm::vec3 &outMin, glm::vec3 &outMax, const std::vector<UUID> *entities) const {
    bool found = false;
    for (const Item &item : m_items) {
        if (!item.bounded) { continue; }
        if (entities != nullptr && std::find(entities->begin(), entities->end(), item.id) == entities->end()) { continue; }
        glm::vec3 center, extents;
        Math::transformedBox(item.transform, item.boundsMin, item.boundsMax, center, extents);
        if (!found) {
            outMin = center - extents;
            outMax = center + extents;
            found = true;
        } else {
            outMin = glm::min(outMin, center - extents);
            outMax = glm::max(outMax, center + extents);
        }
    }
    return found;
}

void MeshList::submitItem(Renderer3D &renderer, const Item &item) const {
    glm::mat4 transform = item.transform;
    if (item.imported) {
        renderer.submit(item.id, transform, item.imported, item.submeshIndex, item.primitiveIndex, item.material);
    } else {
        renderer.submit(item.id, transform, item.mesh, item.material);
    }
}

void MeshList::submitBatch(Renderer3D &renderer, const Batch &batch, const Frustum &frustum) const {
    m_inSight.clear();
    for (uint32_t i = batch.first; i < batch.first + batch.count; i++) {
        const Item &item = m_items[m_together[i]];
        if (item.bounded && !frustum.visible(item.transform, item.boundsMin, item.boundsMax)) { continue; }
        m_inSight.push_back(m_together[i]);
    }
    if (m_inSight.empty()) { return; }
    if (m_inSight.size() == 1) {
        submitItem(renderer, m_items[m_inSight.front()]);
        return;
    }
    // The picking pass gives every entity its id along with its matrix.
    const bool picking = renderer.getMode() == RenderingMode::IDS;
    const uint32_t stride = static_cast<uint32_t>(sizeof(glm::mat4) + (picking ? sizeof(uint32_t) : 0));
    // The transient buffer of the frame is of a fixed size: what has no room in it is drawn alone.
    const size_t room = std::min<size_t>(m_inSight.size(), Miren::availTransientVertexBuffer() / stride);
    for (size_t i = room; i < m_inSight.size(); i++) { submitItem(renderer, m_items[m_inSight[i]]); }
    if (room < 2) {
        for (size_t i = 0; i < room; i++) { submitItem(renderer, m_items[m_inSight[i]]); }
        return;
    }
    Miren::TransientVertexBuffer stream;
    Miren::allocTransientVertexBuffer(&stream, static_cast<uint32_t>(room * stride));
    uint8_t *out = stream.data;
    for (size_t i = 0; i < room; i++) {
        const Item &item = m_items[m_inSight[i]];
        std::memcpy(out, &item.transform, sizeof(glm::mat4));
        if (picking) {
            const uint32_t id = static_cast<uint32_t>(item.id);
            std::memcpy(out + sizeof(glm::mat4), &id, sizeof(uint32_t));
        }
        out += stride;
    }
    renderer.submitEntities(batch.part, stream.handle, static_cast<uint32_t>(room), static_cast<intptr_t>(stream.startVertex));
}

void MeshList::submit(
    Renderer3D &renderer, const Frustum &frustum, bool shadowPass, const glm::vec3 &cameraPosition
) const {
    PANDA_PROFILE_SCOPE_N("World: meshes");
    for (const Batch &batch : m_batches) { submitBatch(renderer, batch, frustum); }
    struct Blended {
        float distance; // from the camera to the middle of the bounds
        const Item *item;
    };
    std::vector<Blended> blended;
    for (uint32_t index : m_alone) {
        const Item &item = m_items[index];
        if (item.bounded && !frustum.visible(item.transform, item.boundsMin, item.boundsMax)) { continue; }
        if (!item.blended) {
            submitItem(renderer, item);
            continue;
        }
        // A blended surface waits until the opaque scene is drawn; it casts no shadow.
        if (shadowPass) { continue; }
        const glm::vec3 middle = item.bounded ? (item.boundsMin + item.boundsMax) * 0.5f : glm::vec3(0.f);
        blended.push_back({glm::distance(glm::vec3(item.transform * glm::vec4(middle, 1.f)), cameraPosition), &item});
    }
    std::stable_sort(blended.begin(), blended.end(), [](const Blended &a, const Blended &b) {
        return a.distance > b.distance;
    });
    for (const Blended &entry : blended) { submitItem(renderer, *entry.item); }
}

} // namespace Panda::RenderSystem
