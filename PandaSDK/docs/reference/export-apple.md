# iPhone and iPad

Two values sign a game for a device. Set them at the top of `Export/CMakeLists.txt`, press **Build**, and
Xcode installs it.

```cmake
set(GAME_BUNDLE_IDENTIFIER "com.example.mygame")
set(GAME_DEVELOPMENT_TEAM "ABCDE12345") # Xcode → Settings → Accounts
```

They may be chosen in Xcode instead: **Open in Xcode**, Signing & Capabilities. Then they are in no file of
the project, and stay as long as the build folder does. Everything else changed in Xcode goes with the next
export: what must last belongs in `Export/`.

| | |
|---|---|
| which devices | `XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY` in `Export/CMakeLists.txt`: `"1,2"` is the iPhone and the iPad |
| how it is held | `UISupportedInterfaceOrientations` in `Export/native/IOS/Info.plist`; a new project has both landscapes |
| the oldest system | iOS 15, macOS 14. Ask for a newer one with `CMAKE_OSX_DEPLOYMENT_TARGET`, before `find_package(PandaSDK)` |

The game has the whole screen, and the first swipe from its edge. An iPad with iPadOS 26 does not turn a
landscape game: held upright, it shows the game smaller.
