# A system

The code of a module in the frame of a world: a name and a few functions.

```cpp
struct BeaconsState { float phase = 0.f; };

void blink(World &world, double deltaTime) {
    BeaconsState &state = world.context<BeaconsState>(); // one for each world
    state.phase += static_cast<float>(deltaTime);

    auto view = world.getAllEntitiesWith<BeaconComponent>();
    for (auto handle : view) {
        if (!world.isValidEntt(handle)) { continue; } // deleted, but undo can bring it back
        const BeaconComponent &beacon = view.get<BeaconComponent>(handle);
        const glm::mat4 place = world.getWorldSpaceTransformMatrix(world.entity(handle));
        // …
    }
}
```

| Hook | When, while the world runs |
|---|---|
| `preFixed` | once a frame, before the steps |
| `fixed` | once a step of 1/60 s: none, one or several in a frame |
| `postPhysics` | after the steps, the bodies are in their places |
| `update` | once a frame |
| `postUpdate` | after it: cameras, things that follow |

**The order** within a hook: `system.after = {"physics"}`, `system.before = {"physics.step"}`. `"*"` is
everybody else. A system that is not there is no trouble.

Next: [drawing](drawing.md), [when a world starts and stops](world-lifecycle.md).
