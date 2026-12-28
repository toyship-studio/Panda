# iPhone and iPad

A game for a device is signed: it has an identifier and a team.

## C++, C, Rust, Zig

Write both in `Export/CMakeLists.txt`, press **Build**, and Xcode installs it.

```cmake
panda_add_game(Game
    BUNDLE_IDENTIFIER "com.example.mygame"
    DEVELOPMENT_TEAM "ABCDE12345" # Xcode → Settings → Accounts
)
```

They may be chosen in Xcode instead: **Open in Xcode**, Signing & Capabilities. Then they are in no file of
the project, and stay as long as the build folder does. Everything else changed in Xcode goes with the next
export: what must last belongs in `Export/`.

| | |
|---|---|
| which devices | the iPhone and the iPad. The iPhone alone: `set_target_properties(Game PROPERTIES XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1")`, after `panda_add_game` |
| how it is held | `UISupportedInterfaceOrientations` in `Export/native/IOS/Info.plist`; a new project has both landscapes |
| the oldest system | iOS 15, macOS 14. Ask for a newer one with `set(CMAKE_OSX_DEPLOYMENT_TARGET 17.0)`, before the line that includes the SDK |

## Swift

**Open in Xcode**: the project is `MyGame.xcodeproj`, the target **Game**. All of this is set there and stays:
the file is yours. The icon is `Export/Game/Assets.xcassets`.

---

The game has the whole screen, and the first swipe from its edge. An iPad with iPadOS 26 does not turn a
landscape game: held upright, it shows the game smaller.
