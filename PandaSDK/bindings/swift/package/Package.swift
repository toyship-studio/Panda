// swift-tools-version: 6.2
import PackageDescription

// The engine, for a project written in Swift: the game API and the interface as sources, and the
// plugin that finds the scripts of a project. The functions behind the two C modules are in the
// libraries of the PandaSDK, which the game is linked with.
let package = Package(
    name: "Panda",
    platforms: [.macOS(.v14), .iOS(.v15)],
    products: [
        .library(name: "Bamboo", targets: ["Bamboo"]),
        .library(name: "PandaUI", targets: ["PandaUI"]),
        .plugin(name: "ListScripts", targets: ["ListScripts"]),
    ],
    targets: [
        .target(name: "Bamboo", dependencies: ["PandaUI", "CBamboo"], path: "Bamboo"),
        .target(name: "PandaUI", dependencies: ["CPandaUI"], path: "PandaUI"),
        .target(name: "CBamboo", dependencies: ["CPandaUI"], path: "CBamboo"),
        .target(name: "CPandaUI", path: "CPandaUI"),
        .plugin(name: "ListScripts", capability: .buildTool(), dependencies: ["ListScriptsTool"], path: "ListScripts"),
        .executableTarget(name: "ListScriptsTool", path: "ListScriptsTool"),
    ]
)
