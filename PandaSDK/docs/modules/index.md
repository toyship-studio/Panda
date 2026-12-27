# A module

A large system of the engine, linked into the editor and into every game that wants it: physics, sound,
particles, terrain.

Your game is not a module, it is [scripts](../start/script.md). A module gives the engine what no script can.

```cpp
void Panda::Beacons::registerExtensions(Extensions &extensions) {
    extensions.components.add(componentType<BeaconComponent>("beaconComponent", encodeBeacon, decodeBeacon));

    WorldSystem system;
    system.name = "beacons";
    system.update = blink; // void blink(World &world, double deltaTime)
    extensions.worldSystems.add(std::move(system));
}
```

The core knows no module by name. It has [lists](engine-part.md), and a module adds to them.

| Read in `Modules/` | To see |
|---|---|
| `Particles` | the smallest: a component, a system, a shader |
| `Physics` | a running world, an API for scripts |
| `Audio` | a service of the whole application |
| `Terrain` | everything: files of its own and the tools to edit them |

Start with [the folder](layout.md). Before you send it: [the checks](build-and-test.md).
