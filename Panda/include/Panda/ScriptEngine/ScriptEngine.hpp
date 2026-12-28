#pragma once

#include <Panda/ScriptEngine/Manifest/ScriptBundleManifest.hpp>
#include <Panda/ScriptEngine/ABI/ScriptApi.hpp>
#include <filesystem>
#include <functional>

namespace Panda {

struct ScriptEngineConfig {
    std::filesystem::path dllPath;
    std::string dllName;
    // Where to copy the folder of the library before loading. The copy is what gets
    // loaded, so the original in dllPath is never locked and the scripts can be
    // rebuilt while the engine is running. Empty — load the original.
    std::filesystem::path shadowCachePath;
};

class ScriptEngine {
public:
    ScriptEngine();
    ~ScriptEngine();
    bool reload(ScriptEngineConfig config);
    // Full path of the config's library file (platform name prefix/suffix) — for the
    // editor's mtime synchronization of Reload, without duplicating the name decoration.
    static std::filesystem::path libraryFilePath(const ScriptEngineConfig &config);
    bool loadStatic(LoadScriptPluginFn entrypoint);
    bool isLoaded();
    ScriptBundleManifest getManifest();
    // Whether the loaded scripts are behind what they are built of: the sources changed since, or
    // another build lies on disk. A world may then hold values of fields the next build will have,
    // and they are kept (ScriptSystem::syncWithManifest). The host of the scripts says it — the
    // editor; a game runs the scripts it was built with, and they are never behind.
    bool isOutdated() const {
        return m_outdated && m_outdated();
    }
    void setOutdated(std::function<bool()> outdated) {
        m_outdated = std::move(outdated);
    }
    // The scripts go, with what they made: the instances, the meshes and the textures. After the
    // worlds that hold scripts, before the asset handler closes.
    void terminate();

private:
    bool bindPluginApi(const ScriptPluginApi *pluginApi);

    ScriptBundleManifest m_manifest;
    std::function<bool()> m_outdated;
    void *m_lib;
    void (*m_unloadLib)(void *);
    bool m_isStatic;
};

} // namespace Panda
