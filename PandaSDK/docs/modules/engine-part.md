# What a module can add

One function fills the lists of the engine. It is called once, before the first world.

```cpp
#include <Panda/Packages/PackageEntry.hpp>

PANDA_PACKAGE_ENGINE_ENTRY(Panda::Beacons::registerExtensions)
```

| List of `Extensions` | You add |
|---|---|
| `components` | [a component](components.md) |
| `worldSystems` | [a system](world-systems.md): code in the frame of a world |
| `appSystems` | [a service](world-lifecycle.md) of the whole application |
| `resourceProviders`, `shaderTemplates`, `sceneShaders`, `meshLayouts` | [shaders, materials, meshes](resources.md) |
| `settings` | [settings](settings.md) of the project |
| `assetKinds` | [a kind of file](asset-kinds.md) |
| `scriptHostApis` | [an API for scripts](script-api.md) |

- The function only fills lists. No files, no graphics, no worlds yet.
- What belongs to a world lives in `World::context<T>()`, never in a global: the editor has two worlds.
- No `#include` of a module in the core or in the editor. What is missing there becomes one more list.
