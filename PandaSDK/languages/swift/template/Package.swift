// swift-tools-version: 6.2
import PackageDescription

// The scripts of the game as a Swift package. Xcode, `swift build` and any editor that knows Swift
// open the folder of the project by it, and the editor of the engine builds the game with it.
//
// `Panda` is the engine: a build of the scripts copies it into Scripts/___PROJECTNAME___/sdk/ from
// the PandaSDK it is made with, so build them in the editor once before Xcode is opened. Another
// package the scripts use is added next to it.
let package = Package(
    name: "___PROJECTNAME___",
    platforms: [.macOS(.v14), .iOS(.v15)],
    products: [.library(name: "scripts", type: .static, targets: ["___PROJECTNAME___"])],
    dependencies: [.package(name: "Panda", path: "Scripts/___PROJECTNAME___/sdk")],
    targets: [
        .target(
            name: "___PROJECTNAME___",
            dependencies: [.product(name: "Bamboo", package: "Panda"), .product(name: "PandaUI", package: "Panda")],
            path: "Scripts/___PROJECTNAME___/src",
            plugins: [.plugin(name: "ListScripts", package: "Panda")]
        )
    ]
)
