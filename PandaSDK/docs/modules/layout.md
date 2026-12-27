# The folder of a module

A new folder in `Modules/` is a new module. The build finds it by itself.

```
Modules/Beacons/
  module.json       its name and what it needs
  CMakeLists.txt
  engine/           goes into every game        include/  src/  resources/
  editor/           goes into the editor only   include/  src/  resources/
  sdk/              the API for scripts         include/Bamboo/  src/Bamboo/
```

```json
{
    "manifestVersion": 1,
    "id": "com.example.beacons",
    "name": "Beacons",
    "version": "0.1.0",
    "parts": ["engine", "editor"],
    "dependencies": [{ "id": "dev.pandaengine.physics", "version": "^0.1.0" }]
}
```

```cmake
cmake_minimum_required(VERSION 3.19)
project(PandaBeacons)
set(CMAKE_CXX_STANDARD 20)

if (NOT COMMAND panda_package)
    include(${PANDA_PACKAGE_CMAKE})
endif ()

panda_package(STATIC_TARGET PandaBeacons EDITOR_STATIC_TARGET PandaBeaconsEditor)
target_link_libraries(PandaBeacons PUBLIC PandaPhysics) # the module it needs
```

- Only `engine` is a must.
- A folder of `resources/` lands in `Resources/` of the editor and of the games. Name it after the module:
  `beacons-shaders`. The `*.hlsl` in it are compiled on the way.
- `-DPANDA_MODULE_BEACONS=OFF` builds the engine without it.
