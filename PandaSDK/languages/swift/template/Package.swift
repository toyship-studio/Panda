// swift-tools-version: 6.2
import PackageDescription

// The code of the game as a Swift package: the scripts, which the editor of the engine loads as a
// library, and the game itself, with its main.swift in Export/Game. Xcode opens the project next to
// this file: it builds both of the same package, the game as an application.
//
// `Panda` is the engine, in the PandaSDK of the editor: .Panda/sdk is a link to it, which the editor
// makes when it opens the project. Another package is added to `dependencies`, and what the scripts
// use of it to the target `Scripts`.
let package = Package(
    name: "___PROJECTNAME___Package",
    platforms: [.macOS(.v14), .iOS(.v15)],
    products: [
        .library(name: "Scripts", targets: ["Scripts"]),
        .library(name: "ScriptLibrary", type: .dynamic, targets: ["Scripts"]),
        .executable(name: "Game", targets: ["Export"]),
    ],
    dependencies: [
        .package(name: "Panda", path: ".Panda/sdk/bindings/swift-panda")
    ],
    targets: [
        .target(
            name: "Scripts",
            dependencies: [
                .product(name: "Bamboo", package: "Panda"),
                .product(name: "PandaUI", package: "Panda"),
            ],
            path: "Scripts/___PROJECTNAME___/src",
            plugins: [.plugin(name: "ListScripts", package: "Panda")]
        ),
        .executableTarget(
            name: "Export",
            dependencies: ["Scripts", .product(name: "PandaRuntime", package: "Panda")],
            path: "Export/Game",
            exclude: ["Assets.xcassets"]
        ),
    ]
)
