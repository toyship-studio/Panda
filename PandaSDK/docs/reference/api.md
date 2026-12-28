# The API by task

`#include <Bamboo/…>`. The headers are short and commented: they are the full description.

| Task | Header |
|---|---|
| the world: load, find, place, destroy | `WorldAPI.hpp` |
| an entity: its name, components, scripts | `EntityAPI.hpp` |
| move, turn, scale | `Components/TransformComponentAPI.hpp` |
| keys, mouse, touches | `Input.hpp`, `Key.hpp` |
| camera, sky, sun, lamps | `Components/CameraComponentAPI.hpp`, `SkyComponentAPI.hpp`, `DirectionalLightComponentAPI.hpp`, `PointLightComponentAPI.hpp` |
| models and sprites on an entity | `Components/MeshComponentAPI.hpp`, `SpriteRendererComponentAPI.hpp` |
| materials, textures, models, fonts | `Assets/MaterialAPI.hpp`, `TextureAPI.hpp`, `MeshAPI.hpp`, `FontAPI.hpp` |
| meshes and textures made while the game runs | `Assets/AssetManagerAPI.hpp` |
| the interface | `<PandaUI/PandaUI.hpp>`, `UI/FontAPI.hpp`, `UI/TextureAPI.hpp` |
| the network | `Net.hpp` |
| work on another thread | `Async.hpp` |
| time, the size of the screen, the cursor, a folder for saves, quit | `ApplicationAPI.hpp` |
| a tap in the hand | `Haptics.hpp` |
| vectors, the log | `Math.hpp`, `Logger.hpp` |

## Modules

A call does nothing in a project that has the module switched off.

| Module | Header |
|---|---|
| Physics | `Physics3DAPI.hpp`: ray casts<br>`CharacterMoverAPI.hpp`: walking<br>`Joint3DAPI.hpp`: what a joint holds<br>`Components/`: bodies, a mesh collider, the wheel, prismatic, distance and motor joints |
| Audio | `AudioAPI.hpp`: the volumes<br>`Components/AudioSourceComponentAPI.hpp`: play, stop, one shot, pitch |
| Particles | `Components/ParticleEmitterComponentAPI.hpp`: on and off, `emit`, `emitAt` |
| Terrain | `TerrainAPI.hpp`: heights, ray casts, digging |

## Inside the SDK

| Folder | |
|---|---|
| `include/Bamboo`, `include/PandaUI` | the API in C++ |
| `include/CBamboo`, `include/CPandaUI` | the same in C, which the other languages call |
| `bindings/swift-panda`, `bindings/rust`, `languages/` | the modules and the templates of the languages |
| `template/` | what a new project starts with in every language: the assets, the rules for an agent |
| `bindings/*.api.json` | the description of the API, for a language of your own |
| `docs/` | these pages |
