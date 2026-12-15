#include "Panda/Extensions/ComponentTypes.hpp"
#include "Panda/GameLogic/Components/BaseComponents.hpp"
#include "Panda/GameLogic/World.hpp"

#include <Foundation/Foundation.hpp>

#include <algorithm>

namespace Panda {

glm::mat4 Pose::matrix() const {
    glm::mat4 result = glm::mat4_cast(rotation);
    result[0] *= scale.x;
    result[1] *= scale.y;
    result[2] *= scale.z;
    result[3] = glm::vec4(position, 1.f);
    return result;
}

namespace {

    // Every entity under `root` (the root too), with where it stands in the world of the root
    // when the root is at the origin, unturned; its size stays, as the meshes of a copy keep it
    // (InstancedModel).
    template<typename Visit>
    void forEachUnderRoot(Entity root, Visit &&visit) {
        World *world = root.getWorld();
        if (world == nullptr || !root.isValid()) { return; }
        const TransformComponent rootPose = root.calculateWorldSpaceTransform();
        const glm::quat toRoot = glm::inverse(rootPose.getRotation());
        std::vector<UUID> pending{root.getId()};
        while (!pending.empty()) {
            Entity entity = world->getById(pending.back());
            pending.pop_back();
            if (!entity.isValid()) { continue; }
            for (UUID child : entity.getChildEntities()) {
                pending.push_back(child);
            }
            const TransformComponent pose = entity.calculateWorldSpaceTransform();
            Pose local;
            local.position = toRoot * (pose.getPosition() - rootPose.getPosition());
            local.rotation = glm::normalize(toRoot * pose.getRotation());
            local.scale = glm::abs(pose.getScale());
            visit(entity, local);
        }
    }

} // namespace

bool worldHasMain(Entity entity, entt::id_type typeId, bool (*isMain)(Entity)) {
    World *world = entity.getWorld();
    return world != nullptr && world->findMain(typeId, isMain).isValid();
}

void ComponentTypeRegistry::add(ComponentType type) {
    PND_ASSERT_F(find(type.name) == nullptr, "COMPONENT TYPE %s REGISTERED TWICE", type.name.c_str());
    PND_ASSERT_F(find(type.typeId) == nullptr, "COMPONENT TYPE %s: entt TYPE REGISTERED TWICE", type.name.c_str());
    PND_ASSERT(type.prepare != nullptr, "COMPONENT TYPE WITHOUT prepare");
    m_types.push_back(std::move(type));
}

const ComponentType *ComponentTypeRegistry::find(std::string_view name) const {
    for (const ComponentType &type : m_types) {
        if (type.name == name) { return &type; }
    }
    return nullptr;
}

const ComponentType *ComponentTypeRegistry::find(entt::id_type typeId) const {
    for (const ComponentType &type : m_types) {
        if (type.typeId == typeId) { return &type; }
    }
    return nullptr;
}

void ComponentTypeRegistry::forEachReference(Entity entity, const EntityRefVisitor &visit, entt::id_type except) const {
    for (const ComponentType &type : m_types) {
        if (type.entityRefs != nullptr && type.typeId != except && entity.hasComponent(type.typeId)) { type.entityRefs(entity, visit); }
    }
}

void ComponentTypeRegistry::prepare(entt::registry &registry) const {
    for (const ComponentType &type : m_types) {
        type.prepare(registry);
    }
}

std::vector<ComponentTypeRegistry::CopyPart> ComponentTypeRegistry::copyParts(World &world, Entity root) const {
    std::vector<const ComponentType *> given;
    for (const ComponentType &type : m_types) {
        if (type.copies.place != nullptr && (type.copies.wanted == nullptr || type.copies.wanted(world))) {
            given.push_back(&type);
        }
    }
    std::vector<CopyPart> parts;
    if (given.empty()) { return parts; }
    forEachUnderRoot(root, [&](Entity entity, const Pose &pose) {
        for (const ComponentType *type : given) {
            if (entity.hasComponent(type->typeId)) { parts.push_back({type, entity, pose}); }
        }
    });
    return parts;
}

void ComponentTypeRegistry::placeCopies(
    World &world, UUID owner, uint64_t key, const std::vector<CopyPart> &parts, const Pose *copies, uint32_t count
) const {
    if (count == 0) { return; }
    for (const CopyPart &part : parts) {
        CopyGroup group;
        group.owner = owner;
        group.key = key;
        group.part = part.entity;
        group.partPose = part.pose;
        group.copies = copies;
        group.count = count;
        part.type->copies.place(world, group);
    }
}

void ComponentTypeRegistry::clearCopies(World &world, UUID owner, uint64_t key) const {
    for (const ComponentType &type : m_types) {
        if (type.copies.clear != nullptr) { type.copies.clear(world, owner, key); }
    }
}

std::vector<std::string> ComponentTypeRegistry::leftOutOfCopies(Entity root) const {
    std::vector<std::string> names;
    forEachUnderRoot(root, [&](Entity entity, const Pose &) {
        for (const ComponentType &type : m_types) {
            if (!type.serialized || type.copies.kept || type.copies.place != nullptr) { continue; }
            if (!entity.hasComponent(type.typeId)) { continue; }
            // Every entity has the builtin ones: of them the scripts are named, when there are any.
            if (type.builtin) {
                const bool scripts = type.typeId == entt::type_hash<ScriptListComponent>::value() &&
                                     !entity.getComponent<ScriptListComponent>().scripts.empty();
                if (!scripts) { continue; }
            }
            if (std::find(names.begin(), names.end(), type.name) == names.end()) { names.push_back(type.name); }
        }
    });
    return names;
}

} // namespace Panda
