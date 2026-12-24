#pragma once

#include <vector>

namespace Panda {

class Entity;
class World;

// World scripts — functions over the ScriptListComponent view: reconciling classes and fields with
// the manifest of the loaded DLL, instances at Play start and their teardown, the
// fixedUpdate/update/lateUpdate traversals in class order (ScriptClassManifest::order) with a
// budget for applying the scripts' background tasks.
namespace ScriptSystem {

    // Classes and fields of the containers — by the manifest: unknown classes are logged, a field
    // the class has and the container has not gets the default, and a value the class has no
    // field for (there is none of its name, or it is of another type) is dropped. Not while the
    // loaded scripts are behind their sources (ScriptEngine::isOutdated): the next build may have
    // the field — a pull brings a script and the worlds that use it together —, so the value is
    // kept, out of sight, and written to the file of the world as it came (ScriptField::inBuild).
    void syncWithManifest(World &world);
    // Play start: script instances, id binding and passing field values to the DLL.
    void instantiate(World &world);
    // Entities that appeared in a running world (a duplicate, an instance of a world): their
    // script instances with the values of the fields, then `start` of each in class order.
    void instantiate(World &world, const std::vector<Entity> &entities);
    void start(const std::vector<Entity> &entities);
    // Play stop: background tasks are stopped before instance teardown (workers hold references).
    void shutdown(World &world);
    void start(World &world);
    // Before every physics step, with the step length: the transforms hold the exact body poses.
    void fixedUpdate(World &world, double stepTime);
    // Frame: finished background tasks are applied before update (scripts see the result in the
    // same frame), then update and lateUpdate in class order.
    void update(World &world, double deltaTime);
    void lateUpdate(World &world, double deltaTime);
    // The application gained or lost the focus of the game (the editor: the Game tab, the game: the
    // window), was suspended or resumed (minimized; the background of a mobile platform): every
    // script of the running world, in class order.
    void applicationFocus(World &world, bool focused);
    void applicationPause(World &world, bool paused);

} // namespace ScriptSystem

} // namespace Panda
