#pragma once

#include "Base.hpp"

#include <optional>
#include <vector>

namespace Bamboo {

namespace WorldAPI {
    void load(WorldHandle world);
    EntityHandle findByTag(const char *tag);
    std::vector<EntityHandle> findAllByTag(const char *tag);
    EntityHandle createEntity(const char *tag);
    // A duplicate of an entity of the world, with everything under it, next to it. The copy is
    // whole when the call returns: its bodies are in the simulation and its scripts have had
    // their `start`. An invalid handle comes back when there is no such entity.
    EntityHandle instantiate(EntityHandle original);
    // The same under a parent, and at a place: the position and the rotation of the root of the
    // copy in the space of its parent (of the world, without one), as TransformComponentAPI has
    // them. What is not given stays as the original has it. The copy is at its place before its
    // scripts start.
    EntityHandle instantiate(EntityHandle original, EntityHandle parent);
    EntityHandle instantiate(EntityHandle original, Vec3 position);
    EntityHandle instantiate(EntityHandle original, Vec3 position, Quat rotation);
    EntityHandle instantiate(EntityHandle original, EntityHandle parent, Vec3 position);
    EntityHandle instantiate(EntityHandle original, EntityHandle parent, Vec3 position, Quat rotation);
    // A new instance of a world — a field of the type WorldHandle names it — in the running world:
    // its root and everything under it, what a world placed in another is in the editor. Without
    // a parent the root stands at the top of the running world. The entities under the root get
    // the ids of an instance (derived from the id of the root), so a game that places the same
    // world twice tells their parts apart. The instance is whole when the call returns, as a
    // duplicate is; the parent and the place as above. An invalid handle comes back when the
    // world holds nothing.
    EntityHandle instantiate(WorldHandle world);
    EntityHandle instantiate(WorldHandle world, EntityHandle parent);
    EntityHandle instantiate(WorldHandle world, Vec3 position);
    EntityHandle instantiate(WorldHandle world, Vec3 position, Quat rotation);
    EntityHandle instantiate(WorldHandle world, EntityHandle parent, Vec3 position);
    EntityHandle instantiate(WorldHandle world, EntityHandle parent, Vec3 position, Quat rotation);
    // The entity (with its children) is destroyed when the callbacks that are running now are
    // over: a script may destroy any entity, its own included, from any callback. Until then the
    // entity is still in the world.
    void destroyEntity(EntityHandle entity);
}; // namespace WorldAPI

} // namespace Bamboo
