// swift-tools-version: 6.2
import PackageDescription

// The engine, for a project written in Swift: the game API and the interface as sources, the
// runtime of a game, and the plugin that finds the scripts of a project. Behind the C modules are
// the libraries of the PandaSDK this package lies in, lib/<platform>: PandaSDK for the scripts, and
// PandaRuntime for what a game has besides.
//
// The folder of iOS is not named here: a device and its simulator are one platform to a package, and
// each has its own. The Xcode project of a game tells the linker which (LIBRARY_SEARCH_PATHS).
let libraries = Context.packageDirectory + "/../../lib"

func frameworks(_ names: String..., on platforms: [Platform]) -> [LinkerSetting] {
    names.map { .linkedFramework($0, .when(platforms: platforms)) }
}

func system(_ names: String..., on platform: Platform) -> [LinkerSetting] {
    names.map { .linkedLibrary($0, .when(platforms: [platform])) }
}

// What the scripts are linked with. On Linux a library with Swift in it stays in the process when
// the editor lets it go: the Swift runtime keeps what it learned of its types.
let scripts: [LinkerSetting] = [
    .unsafeFlags(["-L\(libraries)/macos"], .when(platforms: [.macOS])),
    .unsafeFlags(["-L\(libraries)/linux", "-Xlinker", "-z", "-Xlinker", "nodelete"], .when(platforms: [.linux])),
    .unsafeFlags(["-L\(libraries)/windows"], .when(platforms: [.windows])),
    .linkedLibrary("PandaSDK"),
    .linkedLibrary("c++", .when(platforms: [.macOS, .iOS])),
]
    + frameworks("Foundation", on: [.macOS, .iOS])
    + system("stdc++", "curl", on: .linux)
    + system("winhttp", "ws2_32", on: .windows)

// What a game is linked with besides. A linker of Linux reads the libraries once, in their order: the
// one of the scripts is named again, after the runtime that needs it. On Windows a game has no
// console, and its entry is main.
let windowed = ["-Xlinker", "/SUBSYSTEM:WINDOWS", "-Xlinker", "/ENTRY:mainCRTStartup"]
let game: [LinkerSetting] = [
    .unsafeFlags(windowed, .when(platforms: [.windows])),
    .linkedLibrary("PandaRuntime"),
    .linkedLibrary("PandaSDK"),
]
    + frameworks("CoreFoundation", "Metal", "QuartzCore", "CoreAudio", "AudioToolbox", on: [.macOS, .iOS])
    + frameworks("Cocoa", "IOKit", "CoreServices", "OpenGL", on: [.macOS])
    + frameworks("UIKit", "OpenGLES", "MetalKit", "CFNetwork", "SystemConfiguration", "AVFoundation", on: [.iOS])
    + system("GL", "X11", on: .linux)
    + system("opengl32", "gdi32", "user32", "shell32", "d3d11", "dxgi", "d3dcompiler", "dxguid", on: .windows)

let package = Package(
    name: "Panda",
    platforms: [.macOS(.v14), .iOS(.v15)],
    products: [
        .library(name: "Bamboo", targets: ["Bamboo"]),
        .library(name: "PandaUI", targets: ["PandaUI"]),
        .library(name: "PandaRuntime", targets: ["PandaRuntime"]),
        .plugin(name: "ListScripts", targets: ["ListScripts"]),
    ],
    targets: [
        .target(name: "Bamboo", dependencies: ["PandaUI", "CBamboo"], path: "Bamboo"),
        .target(name: "PandaUI", dependencies: ["CPandaUI"], path: "PandaUI"),
        .target(name: "CBamboo", dependencies: ["CPandaUI"], path: "CBamboo", linkerSettings: scripts),
        .target(name: "CPandaUI", path: "CPandaUI"),
        .target(name: "PandaRuntime", dependencies: ["CBamboo"], path: "PandaRuntime", linkerSettings: game),
        .plugin(name: "ListScripts", capability: .buildTool(), dependencies: ["ListScriptsTool"], path: "ListScripts"),
        .executableTarget(name: "ListScriptsTool", path: "ListScriptsTool"),
    ]
)
