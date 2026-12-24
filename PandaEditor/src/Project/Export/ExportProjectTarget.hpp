#pragma once

namespace Panda {

// What a game is exported for, and with what: the project cmake generates is the one the
// machine builds with — Xcode on a Mac, Visual Studio on Windows, makefiles on Linux.
enum class ExportProjectTarget {
    XcodeMacOS,
    XcodeIOSSimulator,
    XcodeIOSDevice,
    VisualStudioWindows,
    MakefilesLinux,
};

} // namespace Panda
