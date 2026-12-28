#include "PandaSdkLocator.hpp"

#include "SystemTools.hpp"

#include <Fern/Fern.hpp>

#include <filesystem>

namespace Panda {

namespace {

    std::optional<path_t> findAtOrAbove(const path_t &start) {
        std::error_code error;
        for (path_t folder = std::filesystem::absolute(start, error); !folder.empty(); folder = folder.parent_path()) {
            for (const path_t &sdk : {folder / "PandaSDK", folder / "bin" / "PandaSDK"}) {
                // Its libraries tell a package from the folder of its sources in the repository of the engine.
                if (std::filesystem::is_directory(sdk / "lib", error)) { return sdk; }
            }
            if (folder == folder.parent_path()) { break; }
        }
        return std::nullopt;
    }

} // namespace

std::optional<path_t> findPandaSdk() {
    if (std::optional<path_t> sdk = findAtOrAbove(Fern::getStaticResourcesPath())) { return sdk; }
    return findAtOrAbove(std::filesystem::current_path());
}

bool linkPandaSdk(const path_t &project) {
    const std::optional<path_t> sdk = findPandaSdk();
    return !sdk || SystemTools::linkFolder(project / ".Panda" / "sdk", *sdk);
}

} // namespace Panda
