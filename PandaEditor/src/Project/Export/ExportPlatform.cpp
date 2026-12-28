#include "Project/Export/ExportPlatform.hpp"

#include <Foundation/PlatformDetection.hpp>

namespace Panda {

const std::vector<ExportPlatform> &exportPlatforms() {
    static const std::vector<ExportPlatform> s_platforms = {
#if defined(PLATFORM_MACOS)
        ExportPlatform::MacOS, ExportPlatform::IOSSimulator, ExportPlatform::IOSDevice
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
        case ExportPlatform::IOSSimulator: return "iOS Simulator";
        case ExportPlatform::IOSDevice: return "iOS Device";
        case ExportPlatform::Windows: return "Windows";
        case ExportPlatform::Linux: return "Linux";
    }
    return "";
}

const char *exportPlatformName(ExportPlatform platform) {
    switch (platform) {
        case ExportPlatform::MacOS: return "macos";
        case ExportPlatform::IOSSimulator: return "ios-simulator";
        case ExportPlatform::IOSDevice: return "ios-device";
        case ExportPlatform::Windows: return "windows";
        case ExportPlatform::Linux: return "linux";
    }
    return "";
}

} // namespace Panda
