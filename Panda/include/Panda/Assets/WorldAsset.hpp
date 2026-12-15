#pragma once

#include "Panda/Assets/Base/Asset.hpp"
#include "Panda/GameLogic/World.hpp"

#include <functional>
#include <memory>

namespace Panda {

// A world as an asset: what a reference to a world file resolves to — the start world of the
// project, a field of a script, a layer of a terrain, the particle of an emitter — and the
// template the instances of the world are copies of (World::instantiate, context/instances.md).
// The template is the world of the file in a world of its own, read when it is first asked for:
// a world a game only goes to (WorldAPI::load) is never read here. It is expanded: an instance of
// another world placed in it is entities like the rest, marked with where they came from
// (InstanceComponent). It never runs and is never drawn. What a system built from the template
// (the meshes it draws, the shapes of its colliders) is stale when the asset is another object
// (Asset::serial): the world was read again.
class WorldAsset final : public Asset {
public:
    // `read` fills the template when it is first asked for: the editor from the `.world` file
    // (Instances::loadTemplate), a game from the cooked one. None — the world holds nothing (its
    // file is missing).
    explicit WorldAsset(std::function<void(World &)> read = {})
        : Asset(AssetType::WORLD)
        , m_read(std::move(read)) {}

    World &world() {
        if (!m_world) {
            m_world = std::make_unique<World>();
            std::function<void(World &)> read = std::move(m_read);
            m_read = nullptr;
            if (read) { read(*m_world); }
        }
        return *m_world;
    }
    // The root of the world: its one entity without a parent. Invalid — the world holds no
    // entity (its file is missing or empty).
    Entity root() {
        World &template_ = world();
        Entity root = template_.getById(m_root);
        if (root.isValid()) { return root; }
        const std::vector<UUID> roots = template_.orderedChildren(UUID(0));
        m_root = roots.empty() ? UUID(0) : roots.front();
        return template_.getById(m_root);
    }

private:
    std::function<void(World &)> m_read;
    std::unique_ptr<World> m_world;
    UUID m_root = 0;
};

} // namespace Panda
