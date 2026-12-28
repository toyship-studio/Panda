# What a game carries

The game takes the start world and everything it can reach from there. There is no list to keep.

- A world names its models, materials, sounds and fonts.
- A script names the rest with its [fields](fields.md): a texture, or a world to go to.
- The settings of the project, the modules it has on, the shaders for the platform.

What nothing reaches stays out: the **Left Out** tab of the Export window lists it with its sizes. If the
game needs one of those, give it to a field of a script.

## Files

| | |
|---|---|
| `Export/build/<platform>-<debug or release>/` | the game |
| `Export/CMakeLists.txt` | its identifier: yours to edit |
| `Export/native/`, `Export/EntryPoint/` | its icon and its `main`: yours too |
| `.Panda/Cooked/Runtime/Assets.pak` | the data, as the GPU takes it: nothing is parsed on the player's machine |
| `.Panda/Cooked/report.json` | what the data weighs, file by file |

Worlds placed in worlds become plain entities: the game loads them for nothing.

## From a terminal

With `PANDA_SDK_DIR` set to `<PandaSDK>/lib/cmake/PandaSDK`:

```sh
Scripts/MyGame/scripts/configure_export.sh macos-release
Scripts/MyGame/scripts/build_export.sh macos-release
```

They take the data the editor cooked last: **Cook Only** in the window makes it alone.

See also: [iPhone and iPad](export-apple.md), [A build that checks itself](export-check.md).
