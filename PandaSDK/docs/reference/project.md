# The project

A project is a folder. Everything in it is text or your own files.

| | |
|---|---|
| `Assets/` | worlds, textures, models, materials, sounds. An asset is a file in here and nowhere else |
| `Scripts/<name>/` | the code |
| `Export/` | the build of the game, yours to change |
| `Package.swift`, `<name>.xcodeproj`, `Cargo.toml`, `build.zig`, `.clangd` | what the tools of the language look for |
| `.Panda/project.json` | the settings |
| `.Panda/sdk` | a link to the engine, made by the editor |
| `.Panda/` | the rest: caches and your session. The `.gitignore` leaves them out |

## `project.json`

```json
{
    "name": "MyGame",
    "language": "cpp",
    "startWorld": "Assets/world.world",
    "shaderFeatures": ["lights", "lamps", "shadows", "environment"],
    "disabledModules": ["dev.pandaengine.terrain"],
    "mcp": { "enabled": true, "port": 7717 },
    "shadows": { "distance": 60 }
}
```

| | |
|---|---|
| `name` | the name of the game, of the script folder and of the folder of the saves |
| `language` | `cpp`, `c`, `swift`, `rust`, `zig` |
| `startWorld` | where the game begins |
| `shaderFeatures` | [what a frame may have](budget.md); without the key, everything |
| `disabledModules` | the modules to switch off: `dev.pandaengine.audio`, `.particles`, `.physics`, `.terrain` |
| `mcp` | the door for [agents](mcp.md) |

## What a frame may cost

The same for every world of the game. Write only what you change.

| | |
|---|---|
| `shadows` | `cascadeCount` 3 (1–4), `tileSize` 1024, `distance` 100 (m), `lampTileSize` 512; against stripes: `slopeBias` 2, `normalOffset` 1, `receiverBias` 0.5 |
| `ambientOcclusion` | `slices` 3 (1–8), `steps` 4 (1–12), `fullResolution` false |
| `occlusionVolume` | the light under plants: `aoStrength` 0.8, `sunStrengthNear` 0.3, `sunStrengthFar` 0.8, `extinction` 0.7, `surfaceOffset` 2, `contrast` 1, `cellSize` 2 (m), `windowChunks` 8 (2–8) |
| `terrain` | `lod1` 120, `lod2` 240, `drawDistance` 0 (no limit), `ring2Width` 4, `ring3Width` 16, `ring4Width` 32 |
| `flora` | in meters: `grass` 80, `grassDissolve` 0, `tree` 80, `imposter` 4000 |

How a world **looks** is not here: that is [components](components.md) of its entities.

## The editor's own files

Settings, keys and plugins belong to you, not to the project:

- macOS `~/Library/Application Support/Panda`
- Windows `%APPDATA%\Panda`
- Linux `~/.local/share/Panda`

`.Panda/session.json` keeps the open tabs and the cameras. Delete it at any time.
