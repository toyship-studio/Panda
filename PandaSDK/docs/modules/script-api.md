# The script API

Project scripts talk to the engine through a C ABI: the script bundle is a dynamic library
built against the prebuilt `PandaSDK`, and every call crosses a table of plain function
pointers. The core table (`ScriptHostApi`) does not grow per module. A module publishes its
own table under a name and a version, the script bundle asks the host for it, and the Bamboo
headers of the module's SDK part wrap the table in a C++ API for scripts.

## The table

The ABI of the table is a public header of the engine part, flat C: a version field first,
then function pointers with plain arguments — handles (`Panda::Scripting::Handle`, the entity
id), numbers, pointers to numbers and to POD structs. No references, no `std::` types, no
engine types.

```cpp
// engine/include/Panda/Terrain/TerrainScriptApi.hpp
#include "Panda/ScriptEngine/ABI/ScriptManifest.hpp" // Handle

namespace Panda::Scripting {

constexpr const char *TERRAIN_HOST_API_NAME = "terrain";
constexpr uint32_t TERRAIN_HOST_API_VERSION = 2;

using TerrainSampleSurfaceFn = uint32_t (*)(Handle entityHandle, float x, float z, float *outHeight, float *outNormal3);
using TerrainRaycastFn = uint32_t (*)(Handle entityHandle, const float *origin3, const float *direction3, float maxDistance, float *outPoint3, float *outNormal3);
…

struct TerrainHostApi final {
    uint32_t version = TERRAIN_HOST_API_VERSION;
    TerrainSampleSurfaceFn sampleSurface = nullptr;
    TerrainRaycastFn raycast = nullptr;
    …
};

} // namespace Panda::Scripting
```

The engine part implements the functions and registers the table:

```cpp
// engine/src/Panda/Terrain/TerrainScriptHost.cpp
#include <Panda/ScriptEngine/InnerScriptHook.hpp> // resolveScriptEntity

namespace {
    uint32_t sampleSurface(Handle entityHandle, float x, float z, float *outHeight, float *outNormal3) {
        Entity entity = resolveScriptEntity(entityHandle, entt::type_hash<TerrainComponent>::value());
        if (!entity.isValid()) { return 0; } // the log says why
        …
        return 1;
    }

    const Scripting::TerrainHostApi s_table{ .version = Scripting::TERRAIN_HOST_API_VERSION, .sampleSurface = sampleSurface, … };
}

extensions.scriptHostApis.add({Scripting::TERRAIN_HOST_API_NAME, Scripting::TERRAIN_HOST_API_VERSION, &s_table});
```

- `resolveScriptEntity(handle, component)` turns the handle into an `Entity` of the running world
  that has the component. A handle that no longer points to anything, or an entity without the
  component, gives an invalid entity and an error in the log, said once in a run of the game: a
  mistake of a script is a no-op, not a crash. Report the mistakes of your own calls the same way
  (`logScriptMistake`).
  `GameContext::getRunningWorld()` is the world the scripts run in (a ray cast without an
  entity). One world runs at a time; while none does it is `nullptr`, and a function returns
  0 and zeros.
- A function never fails loudly: a missing simulation, a bad range return 0 and zeros. Scripts
  are user code.
- The table object lives as long as the process (a static); the registry keeps the pointer.
- The functions run on the main thread, inside the frame of the world; they may mutate the
  module's data and must leave it consistent for the same frame (the terrain remeshes the
  chunks it changed and updates the physics shapes). An asset mutated this way is reported
  with `GameContext::markRuntimeMutatedAsset(id)`, so Stop in the editor reloads it.

## The SDK part

`sdk/include/Bamboo/<Name>API.hpp` is what a project script includes; `sdk/src/Bamboo/<Name>API.cpp`
implements it against the table. The SDK part is compiled into the `PandaSDK` library and its
headers ship in the SDK package as `include/Bamboo/…`: the module's API looks like the core's
to a script.

```cpp
// sdk/include/Bamboo/TerrainAPI.hpp
namespace Bamboo::TerrainAPI {
    bool sampleSurface(EntityHandle terrainEntity, float x, float z, float &outHeight, Vec3 &outNormal);
    …
}

// sdk/src/Bamboo/TerrainAPI.cpp
#include "Bamboo/TerrainAPI.hpp"
#include "Panda/OuterScriptHook.hpp"            // ExternalCalls::hostApiTable_Find
#include <Panda/Terrain/TerrainScriptApi.hpp>   // the table layout

namespace Bamboo::TerrainAPI {
namespace {
    // The table from the host, by name and version; nullptr — the module is not in the game.
    // The script bundle is reloaded as a whole, so the cache lasts for its lifetime.
    const Panda::Scripting::TerrainHostApi *table() {
        static const Panda::Scripting::TerrainHostApi *cached = nullptr;
        if (cached == nullptr && Panda::ExternalCalls::hostApiTable_Find != nullptr) {
            cached = static_cast<const Panda::Scripting::TerrainHostApi *>(Panda::ExternalCalls::hostApiTable_Find(
                Panda::Scripting::TERRAIN_HOST_API_NAME, Panda::Scripting::TERRAIN_HOST_API_VERSION
            ));
        }
        return cached;
    }
}

bool sampleSurface(EntityHandle terrainEntity, float x, float z, float &outHeight, Vec3 &outNormal) {
    if (!Internal::requireMainThreadApi("TerrainAPI::sampleSurface")) { return false; }
    const Panda::Scripting::TerrainHostApi *api = table();
    if (api == nullptr) { return false; }
    float normal[3] = {0.f, 1.f, 0.f};
    const uint32_t ok = api->sampleSurface(terrainEntity.id, x, z, &outHeight, normal);
    outNormal = Vec3(normal[0], normal[1], normal[2]);
    return ok != 0;
}
}
```

- `hostApiTable_Find(name, version)` returns `nullptr` when the module is not registered in
  the host or the version differs; the wrapper then does nothing and returns false or zeros,
  and a game without the module runs with the scripts as they are.
- `Internal::requireMainThreadApi("…")` guards an API that touches the world: the script
  bundle has background jobs (`Bamboo::Async`), and a host call from a worker is a fail-fast
  in debug and a skipped call in release.
- Private headers of the SDK part (a shared table accessor for several files, the Physics
  module's `Internal/PhysicsTable.hpp`) live in `sdk/src` next to the sources.
- A Bamboo header documents units and conventions for the script author (world coordinates,
  degrees, what a failure returns); the engine side is not visible to projects.

## Other languages

A project is written in C++, C, Swift, Rust or Zig ([Scripting](../scripting.md)), and its
scripts call the API of a module as they call the core's. Nothing is written per language: when
the SDK is packaged for the languages, the C form of the API and the modules of Swift and Rust
are written from the Bamboo headers, the comments of the headers included. The SDK part names
the headers that are its API in `sdk/bindings.json`:

```json
{
    "headers": ["Bamboo/AudioAPI.hpp", "Bamboo/Components/AudioSourceComponentAPI.hpp"],
    "handles": ["AudioClipHandle"]
}
```

- `headers` — every public header of the SDK part. One that is not named stops that build of
  the SDK with its name (`Bamboo/TerrainAPI.hpp: the header is a part of the library and the
  rules do not say it`), and so does an SDK part without the file: no language is left without
  a part of an API because nobody remembered it.
- `handles` — the types that are a number naming a thing the engine keeps: a handle made with
  `BAMBOO_ASSET_HANDLE`.
- Functions of a namespace, enums and structures of public fields need no line: they are taken
  for what they are. A class held by reference, a value that is more than its fields and what
  is left out, each with its reason, have lists of their own — the ones of the rules of the
  core, `PandaSDK/bindings/rules.json` (the keys: `PandaUI/bindings/README.md`, "What is
  exported").
- A function is written with the types of Bamboo — numbers, `bool`, texts, enums, handles,
  `Vec3` and the other structures, a `std::vector` or a `std::optional` of those, a
  `std::function`. A signature with a type that has no rule (a `std::map`, a template, a type
  of GLM) stops that build with the name of the member: write it with the types above, which is
  the better API in C++ too, or leave it out in `exclude` with what a caller of another
  language does in its place.
- The everyday build reads none of this. A build for the languages does, and the rules alone
  are read in seconds ([Build, test and ship](build-and-test.md), "The other languages"): run
  that after a change of the headers of the SDK part.

## Components for scripts

A script adds a module component by its registry key — `EntityAPI::addComponent(entity,
"rigidbody3dComponent")` — through the core's `create` of the component type; no table of the
module is needed for that. A component API that reads or writes the fields of a module
component (`Rigidbody3DComponentAPI`) is a part of the module's table like any other call.

## Versioning

The table layout is a contract between the engine of one distribution and the script bundles
built against its SDK; both come from the same source tree, and a bundle is rebuilt for a new
engine. Still, the version is there so that a mismatch is a `nullptr` and not a crash:

- bump `<NAME>_HOST_API_VERSION` whenever the layout changes — a function removed, renamed,
  reordered or given other arguments. Appending a function is safe for an older bundle
  against a newer host, but a newer bundle against an older host would read past the host's
  table; the version avoids the question — a layout change is a new version;
- the core ABI version (`SCRIPT_ABI_VERSION` of `ScriptApi.hpp`) does not change for a
  module's table; it changes only when `ScriptHostApi` or `ScriptPluginApi` change;
- a `Handle`, a `float` triple, a flat POD struct the script fills: the same rules as the core
  ABI. Callbacks from the engine into scripts (events) are not a part of a module table — the
  four contact and sensor callbacks of the physics live in the core `ScriptPluginApi` as
  generic contact events, and a new event kind would be added there.

## Assets in a script API

A script gets an asset from a field of the script or from a component of an entity — never from
a path or a number in the code. This is what lets the cook of a game find everything the game
uses without a list kept by hand ([Exporting a game](../export.md)): a function of a module that
took the path or the id of an asset would name an asset no file names, and the game would work
in the editor and lack the asset after an export. So:

- a sound, a terrain, a mesh the script API acts on is the one a **component** holds (the
  script names the entity: `AudioSourceComponentAPI::play(entity)`), or a handle the script was
  given in a field (`AudioAPI::play(clip)`);
- the SDK part reads the id of a handle with `handle.id()` and makes a handle from the id the
  engine returned with `Bamboo::Internal::HandleAccess::make<MeshHandle>(id)` — the handles of
  the engine's resources have no public constructor from a number;
- a kind of asset of the module that a script should hold in a field gets a handle in the SDK
  part of the module, one line: `BAMBOO_ASSET_HANDLE(AudioClipHandle, "audio");` — the name of
  the handle and the name of the asset kind the module registered (`assetKinds`). A field of
  that handle, or a `std::vector` of them, is then a script field like a texture: the inspector
  shows the asset well of the kind (a folder dropped on a list adds its files), the world file
  holds the id, the cook packs what the fields name. Nothing is added to the core.
