#pragma once

#include "Panda/Extensions/Extensions.hpp"

// Entry point of the engine part of a module (context/plugins.md): contributions to the engine
// registries.
//
//   PANDA_PACKAGE_ENGINE_ENTRY(MyModule::registerExtensions)
//
// Modules are linked statically, the entry point name is unique per module — the build sets
// PANDA_PACKAGE_STATIC_ID=pandaPackageEngine_<id as a C identifier> (panda_package()) and lists the
// entry points of all of them in one table (BuiltinModules.hpp). Hosts call it before the first
// world: the editor and a game — of the modules the project has enabled, the smoke test — of those
// it checks.
#define PANDA_PACKAGE_ENGINE_ENTRY(registerFn)                                                                         \
    void PANDA_PACKAGE_STATIC_ID(Panda::Extensions &extensions) {                                                       \
        registerFn(extensions);                                                                                        \
    }
