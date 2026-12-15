#pragma once

#include "Panda/GameLogic/Entity.hpp"

#include <Rain/Rain.hpp>
#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace Panda {

class World;

// Given every reference to an entity a component holds, one at a time; it may write another id
// into it.
using EntityRefVisitor = std::function<void(UUID &)>;

// Where a thing stands: its place, its turn and its size along each of its axes.
struct Pose {
    glm::vec3 position{0.f};
    glm::quat rotation{1.f, 0.f, 0.f, 0.f};
    glm::vec3 scale{1.f};

    // `local`, given in the frame of this pose, in the frame this pose is given in. A size that
    // differs along the axes is taken along the axes of `local`: exact where this one is uniform.
    Pose operator*(const Pose &local) const {
        return {position + rotation * (scale * local.position), rotation * local.rotation, scale * local.scale};
    }
    glm::mat4 matrix() const;
    bool operator==(const Pose &other) const = default;
};

// Copies of a world a system places many times without entities — the trees of a terrain layer
// (context/instances.md, "Copies that are not entities"): a group of them placed at once, as a
// component of the world sees it.
struct CopyGroup {
    UUID owner = 0;   // the entity of the system that placed them: what touches a copy touches it
    uint64_t key = 0; // the system's name of the group, unique for the owner
    Entity part;      // the entity of the world (of its template) that carries the component
    Pose partPose;    // where it stands in a copy: under the root, the root at the origin, unturned
    const Pose *copies = nullptr; // where the root of each copy stands in the world
    uint32_t count = 0;

    // Every group of an owner (ComponentTypeRegistry::clearCopies).
    static constexpr uint64_t EVERY_GROUP = ~0ull;
};

// What the copies a system places of a world have of a component of the kind. A kind with none
// of it does not work on copies — scripts, lights, sounds, bodies, cameras — and the editor names
// it where a world is given to such a system.
struct ComponentCopies {
    // The copies have it as it is: a mesh the system draws with the copies (InstancedModel), a
    // mark that means nothing on a copy.
    bool kept = false;
    // The kind is given the copies: a group, for each entity of the world that carries the
    // component (the colliders — shapes of a static body that names the owner; an emitter — its
    // particles at every copy), and takes away the groups of an owner under a key
    // (CopyGroup::EVERY_GROUP — all of them).
    void (*place)(World &, const CopyGroup &) = nullptr;
    void (*clear)(World &, UUID owner, uint64_t key) = nullptr;
    // Whether the kind does anything with copies in the world now (the colliders: while its
    // physics runs); null — always.
    bool (*wanted)(World &) = nullptr;
};

// A component type as a contribution to the engine registry (context/plugins.md). The name is the
// component's key in .world and the only identity for the core; the operations are what the core
// does with a component without knowing its type: create a registry pool (a world copy and an
// entity duplicate go through entt pools without the type), write and read. The core and plugins
// register identically, and in their own systems use entt directly by static type.
struct ComponentType final {
    std::string name;         // key in .world: "transformComponent"
    entt::id_type typeId = 0; // entt::type_hash<T>::value(): component pool in the world registry
    bool serialized = true;   // written to .world (the DeletedComponent tombstone is not)
    bool duplicated = true;   // copied into an entity duplicate (Id and Relationship are special)
    // Every entity has it from its creation (the name, the transform, the place in the
    // hierarchy, the scripts): decode writes into the one that is there. Any other component is
    // ADDED by its decode — it must not be on the entity yet.
    bool builtin = false;
    void (*prepare)(entt::registry &) = nullptr; // create the pool: a typeless copy target must have it
    // The value under name: encode is called when the entity HAS the component; decode — when the
    // stream HAS the key (add the component or update the one created by default).
    void (*encode)(Rain::Encoder &, Entity) = nullptr;
    void (*decode)(Rain::Decoder &, Entity) = nullptr;
    // A default component on the entity / the component off it — by name, for the code that does
    // not know the type (the script host's add/remove by name).
    void (*create)(Entity) = nullptr;
    void (*remove)(Entity) = nullptr;
    // The references to entities the component holds — the scripts: their fields of the type
    // entity; a joint: the body it is connected to. A type that holds none leaves it null. A
    // copy of entities points at its own copies through it (a duplicate, a paste, an instance of
    // a world): an id written into a component is a number like any other, and only its type
    // knows that it names an entity.
    void (*entityRefs)(Entity, const EntityRefVisitor &) = nullptr;
    // A kind a world uses one of — the camera, the sun, the sky, the wind (BaseComponents.hpp):
    // whether the component of the entity is the main one, and makes it so or not. Null — the
    // world uses every component of the kind (a mesh, a lamp).
    bool (*isMain)(Entity) = nullptr;
    void (*setMain)(Entity, bool) = nullptr;
    // What the copies a system places of a world without entities have of the component.
    ComponentCopies copies;
};

template<typename T>
ComponentType componentType(
    const char *name, void (*encode)(Rain::Encoder &, Entity), void (*decode)(Rain::Decoder &, Entity)
) {
    ComponentType type;
    type.name = name;
    type.typeId = entt::type_hash<T>::value();
    type.prepare = [](entt::registry &registry) { registry.storage<T>(); };
    type.encode = encode;
    type.decode = decode;
    type.create = [](Entity entity) {
        if constexpr (std::is_empty_v<T>) {
            entity.addTag<T>();
        } else {
            entity.addComponent<T>();
        }
    };
    type.remove = [](Entity entity) { entity.removeComponent<T>(); };
    return type;
}

// The world of the entity has a main component of the type (World::findMain).
bool worldHasMain(Entity entity, entt::id_type typeId, bool (*isMain)(Entity));

// The type of a kind a world uses one of: its `isMain` field says which (World::findMain). A
// component of it made by name (a script, a paste) is the main one in a world that has none, a
// spare next to the main one.
template<typename T>
ComponentType mainComponentType(
    const char *name, void (*encode)(Rain::Encoder &, Entity), void (*decode)(Rain::Decoder &, Entity)
) {
    ComponentType type = componentType<T>(name, encode, decode);
    type.isMain = [](Entity entity) { return entity.getComponent<T>().isMain; };
    type.setMain = [](Entity entity, bool main) { entity.getComponent<T>().isMain = main; };
    type.create = [](Entity entity) {
        T component;
        component.isMain = !worldHasMain(entity, entt::type_hash<T>::value(), [](Entity other) {
            return other.getComponent<T>().isMain;
        });
        entity.addComponent<T>(component);
    };
    return type;
}

// Registry of component types: registration order is the order of keys in .world.
class ComponentTypeRegistry final {
public:
    void add(ComponentType type);
    const std::vector<ComponentType> &types() const {
        return m_types;
    }
    const ComponentType *find(std::string_view name) const;
    const ComponentType *find(entt::id_type typeId) const;
    // Every reference to an entity the components of `entity` hold (entityRefs of their types),
    // to read or to change in place; `except` — the type whose references are left out (0 —
    // none): the authoring side of worlds goes through the references between the entities of
    // an instance without the link of a part to its root (InstanceComponent).
    void forEachReference(Entity entity, const EntityRefVisitor &visit, entt::id_type except = 0) const;
    // Create the pools of all types in the world registry (World::World).
    void prepare(entt::registry &registry) const;

    // Copies of a world placed by a system without entities (CopyGroup). A part is a component
    // of an entity of the world whose kind is given copies and wants them in `world` now, with
    // where the entity stands in a copy. A system asks for the parts of a world once, and places
    // nothing for a world without them.
    struct CopyPart {
        const ComponentType *type = nullptr;
        Entity entity;
        Pose pose;
    };
    // The parts of the world whose root is `root` (an entity of a template), for copies in `world`.
    std::vector<CopyPart> copyParts(World &world, Entity root) const;
    // A group of copies placed at `copies`, given to every part.
    void placeCopies(
        World &world, UUID owner, uint64_t key, const std::vector<CopyPart> &parts, const Pose *copies, uint32_t count
    ) const;
    // The group (owner, key) — CopyGroup::EVERY_GROUP: every group of the owner — taken away from
    // every kind.
    void clearCopies(World &world, UUID owner, uint64_t key) const;
    // The keys of the components under `root` its copies do not have: the kinds that neither keep
    // nor are given copies (a builtin one — the scripts — when it holds something), each once.
    std::vector<std::string> leftOutOfCopies(Entity root) const;

private:
    std::vector<ComponentType> m_types;
};

} // namespace Panda
