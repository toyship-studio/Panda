#pragma once

#include "Panda/GameLogic/Entity.hpp"

namespace Panda {

class World;

// The trees of a terrain layer whose world holds more than meshes — colliders, emitters — as
// copies of that world (context/instances.md, "Copies that are not entities"): the terrain
// places them, the kinds of the components take them (ComponentCopies). A group of copies is
// the trees of a layer in a cell of COPY_CELL × COPY_CELL m; an edit of the trees or of the
// relief under them places the groups of its cells again (TerrainAsset::treeChangesSince), a
// change of the layers, of the place of the terrain or of a tree world — all of them. The state
// is per world (World::context); the copies follow the terrain in a world that runs and in one
// that does not (an editor world shows the emitters of its trees).
namespace TerrainCopies {

    constexpr float COPY_CELL = 64.f;

    // The copies made to agree with the terrains of the world: a frame of the world, running or
    // not (the update of a running world, the scene pass of any).
    void sync(World &world);
    // The world begins to run (after the physics): every copy placed anew, with the kinds that
    // want copies of a running world (the colliders).
    void start(World &world);
    // The world stops (before the physics): every copy taken away, the state with them.
    void stop(World &world);
    // A terrain entity leaves the running world: its copies go with it (one that comes back is
    // placed by the next sync).
    void entityRemoved(World &world, Entity entity);

} // namespace TerrainCopies

} // namespace Panda
