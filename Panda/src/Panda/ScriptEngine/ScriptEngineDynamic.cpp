#include "Panda/ScriptEngine/ScriptEngine.hpp"
#include "Panda/ScriptEngine/InnerScriptHook.hpp"

#include <Foundation/Foundation.hpp>
#include <dylib.hpp>

#include <chrono>
#include <stdexcept>
#include <thread>

namespace Panda {

namespace {

    void unloadDynamicLibrary(void *library) {
        F_DELETE(Foundation::getAllocator(), static_cast<dylib *>(library));
    }

    std::string decoratedLibraryName(const std::string &name) {
        return dylib::filename_components::prefix + name + dylib::filename_components::suffix;
    }

    // The library is loaded from a copy of its folder: the original stays free for a rebuild while
    // the engine runs, and what lies next to it — its symbols, the libraries and the resources of the
    // packages the scripts depend on — lies next to the copy too. Every load has a folder of its
    // own: the system knows an image by its path, and a library may stay in the process after it was
    // let go. Empty — the library is missing or locked.
    std::filesystem::path copyForLoading(const std::filesystem::path &library, const std::filesystem::path &cache) {
        static uint32_t s_copies = 0;
        const std::filesystem::path folder = cache / std::to_string(++s_copies);
        std::error_code error;
        std::filesystem::create_directories(cache, error);
        for (const auto &former : std::filesystem::directory_iterator(cache, error)) {
            std::error_code busy; // Windows holds what is still loaded: it goes the next time
            std::filesystem::remove_all(former.path(), busy);
        }
        if (!std::filesystem::exists(library, error)) { return {}; }
        const auto options = std::filesystem::copy_options::recursive | std::filesystem::copy_options::copy_symlinks;
        // An antivirus or an indexer may hold a file that was just written: it is asked again.
        for (int attempt = 0; attempt < 3; ++attempt) {
            std::filesystem::copy(library.parent_path(), folder, options, error);
            if (!error) { return folder / library.filename(); }
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            std::filesystem::remove_all(folder, error);
        }
        return {};
    }

} // namespace

std::filesystem::path ScriptEngine::libraryFilePath(const ScriptEngineConfig &config) {
    return config.dllPath / decoratedLibraryName(config.dllName);
}

bool ScriptEngine::reload(ScriptEngineConfig config) {
    terminate();
    std::filesystem::path moduleFile = libraryFilePath(config);
    if (!config.shadowCachePath.empty()) {
        moduleFile = copyForLoading(moduleFile, config.shadowCachePath);
        if (moduleFile.empty()) {
            LOG_ERROR_EDITOR(
                "Scripts: can't copy %s from %s (library missing or locked)",
                decoratedLibraryName(config.dllName).c_str(),
                config.dllPath.string().c_str()
            );
            return false;
        }
    }
    try {
        auto *dynamicLibrary = F_NEW(Foundation::getAllocator(), dylib)(moduleFile);
        m_lib = dynamicLibrary;
        m_unloadLib = unloadDynamicLibrary;
        auto loadPlugin =
            dynamicLibrary->get_function<const Panda::ScriptPluginApi *(const Panda::ScriptHostApi *)>("pandaLoadScriptBundle"
            );
        const ScriptPluginApi *pluginApi = loadPlugin(getScriptHostApi());
        if (!bindPluginApi(pluginApi)) { throw std::runtime_error("SCRIPT ENGINE: failed to bind plugin API"); }
    } catch (...) {
        terminate();
        LOG_ERROR("SCRIPT ENGINE: Can't load script dynamic library %s", moduleFile.string().c_str());
        LOG_ERROR_EDITOR("Scripts: can't load dynamic library %s", moduleFile.string().c_str());
        return false;
    }
    return true;
}

} // namespace Panda
