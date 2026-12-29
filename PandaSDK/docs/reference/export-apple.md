# iPhone and iPad

The target is **iOS**.

- **Open in Xcode** to run the game: a device or a simulator is chosen there, next to the scheme.
- **Build** makes the application for a device.

A game for a device is signed: it has an identifier and a team. A simulator needs no team.

## C++, C, Rust, Zig

Write both in `Export/CMakeLists.txt`:

```cmake
panda_add_game(Game
    BUNDLE_IDENTIFIER "com.example.mygame"
    DEVELOPMENT_TEAM "ABCDE12345" # Xcode → Settings → Accounts
)
```

They may be chosen in Xcode instead, in Signing & Capabilities. Then they are in no file of the project,
and stay as long as the build folder does. Everything else changed in Xcode goes with the next
export: what must last belongs in `Export/`.

| | |
|---|---|
| which devices | the iPhone and the iPad. The iPhone alone: `set_target_properties(Game PROPERTIES XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1")`, after `panda_add_game` |
| how it is held | `UISupportedInterfaceOrientations` in `Export/native/IOS/Info.plist`; a new project has both landscapes |
| the oldest system | iOS 15, macOS 14. Ask for a newer one with `set(CMAKE_OSX_DEPLOYMENT_TARGET 17.0)`, before the line that includes the SDK |

## Swift

The project is `MyGame.xcodeproj`, the target **Game**. All of this is set there and stays: the file is yours.
The icon is `Export/Game/Assets.xcassets`.

## The simulator from a terminal

After **Cook Only** in the editor:

```sh
Scripts/MyGame/scripts/configure_export.sh ios-debug   # C++, C, Rust, Zig
cmake --build Export/build/ios-debug --config Debug -- -sdk iphonesimulator

xcodebuild -project MyGame.xcodeproj -scheme Game -destination "generic/platform=iOS Simulator"   # Swift
```

---

The game has the whole screen, and the first swipe from its edge. An iPad with iPadOS 26 does not turn a
landscape game: held upright, it shows the game smaller.
