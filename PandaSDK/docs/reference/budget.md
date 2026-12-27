# What a frame costs

What a project has switched off costs nothing: its passes do not run and its code is in no shader.
**Settings → Project → Rendering**, or `"shaderFeatures"` in [`project.json`](project.md).

| Feature | Gives | Costs |
|---|---|---|
| `lights` | the sun and the ambient light | the light in every pixel |
| `lamps` | point lights and spots, the nearest 8 | a loop over them in every pixel |
| `shadows` | shadows of the sun and of the lamps | the scene drawn again for every cascade and lamp |
| `environment` | the light and the reflections of the sky | a map in memory, a few samples in every pixel |
| `ssao` | dark corners | two passes over the depth |
| `occlusion` | dark caves, forests | bakes on the CPU, a 3D texture |
| `wind` | plants that sway | a little code in their shaders |

- A new project has the first four. Without the key a project has everything.
- `lamps`, `shadows` and `occlusion` bring `lights`.
- It is a decision about the game, not a setting of the player: it does not change while the game runs.

## Cheaper and richer

| | Cheap | Rich |
|---|---|---|
| the sun | `shadowSoftness` 0, one or two cascades, a short `distance` | a soft sun, three or four cascades of 2048 |
| lamps | no feature, or none that casts | many, with shadows |
| occlusion | off on the camera | `slices`, `steps`, `fullResolution` |
| the camera | no bloom, auto exposure, antialiasing | all of them |
| fog | off | on |

To measure one: switch it off, save, and compare the time of the frame in the strip at the bottom of the
editor. The Profiler shows the CPU.
