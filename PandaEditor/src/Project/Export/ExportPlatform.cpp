#include "Project/Export/ExportPlatform.hpp"

#include <Foundation/PlatformDetection.hpp>

namespace Panda {

const std::vector<ExportPlatform> &exportPlatforms() {
    static const std::vector<ExportPlatform> s_platforms = {
#if defined(PLATFORM_MACOS)
        ExportPlatform::MacOS, ExportPlatform::IOS
#elif defined(PLATFORM_WINDOWS)
        ExportPlatform::Windows
#else
        ExportPlatform::Linux
#endif
    };
    return s_platforms;
}

const char *exportPlatformTitle(ExportPlatform platform) {
    switch (platform) {
        case ExportPlatform::MacOS: return "macOS";
        case ExportPlatform::IOS: return "iOS";
        case ExportPlatform::Windows: return "Windows";
        case ExportPlatform::Linux: return "Linux";
    }
    return "";
}

const char *exportPlatformName(ExportPlatform platform) {
    switch (platform) {
        case ExportPlatform::MacOS: return "macos";
        case ExportPlatform::IOS: return "ios";
        case ExportPlatform::Windows: return "windows";
        case ExportPlatform::Linux: return "linux";
    }
    return "";
}

} // namespace Panda
