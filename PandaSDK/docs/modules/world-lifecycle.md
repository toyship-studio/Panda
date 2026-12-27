# When a world runs

A system that keeps something for an entity, a body or a voice, hears when entities come and go.

| Hook | When |
|---|---|
| `start(world)` | the world begins to run: the entities are there, the scripts are not |
| `stop(world)` | it ends; systems stop in the reverse order |
| `entityRemoved(world, entity)` | gone, with all under it |
| `entityRestored(world, entity)` | back after an undo, or a duplicate |
| `componentsChanged(world, entity, typeId)` | a component came or went |
| `transformChanged(world, entity, scale)` | somebody moved it: a script, the gizmo, its parent |

```cpp
void start(World &world) { world.context<BeaconsState>(); }
void stop(World &world) { world.eraseContext<BeaconsState>(); }

void entityRemoved(World &world, Entity entity) {
    BeaconsState *state = world.findContext<BeaconsState>(); // null when the world does not run
    if (state != nullptr) { state->forget(entity); }
}
```

To hear `transformChanged`, call `world.trackEntity(entity)`, and `untrackEntity` when you let it go.

**A service of the application**, a sound device or a mixer, outlives the worlds:

```cpp
AppSystem system;
system.name = "audio";
system.start = openDevice;
system.tick = mix; // every frame, whether a world runs or not
system.stop = closeDevice;
extensions.appSystems.add(std::move(system));
```
