# Assets

Put a file into `Assets/`. The editor gives it an id and keeps it in a small file next to it.

```json
// oak.png.pmeta
{ "id": 2964693931, "type": 1, "meta": { … } }
```

**The id is the asset.** Worlds and materials name it, so a file may be renamed or moved, together with
its `.pmeta`. Commit both; do not write a `.pmeta` by hand.

| File | Becomes | `type` |
|---|---|---|
| `.png` `.jpg` | a texture | 1 |
| `.hdr` | a texture with exact light, for a sky | 1 |
| `.gltf` | a [model](gltf.md) | 6 |
| `.mat` | a [material](materials.md) | 4 |
| `.hlsl` | a [shader](shaders.md) | 3 |
| `.world` | a [world](world-file.md) | 7 |
| `.postfx` | effects over the frame | 8 |
| `.ttf` `.otf` `.ttc` | a font | 11 |
| `.wav` `.ogg` `.mp3` `.flac` | a sound | its own |
| `.terrain` | a terrain | 9 |

## Textures

- **sRGB** is on: right for colors. Switch it off for normals, roughness, masks and noise.
- **Compressed** is on: a quarter of the memory, a small loss. Switch it off for pixel art, lookup tables
  and pictures of the interface.

## Changes on disk

- The editor takes a changed file by itself when it is in front; an agent asks for it with `reload`.
- A file with unsaved edits stays as the editor has it. Saving asks which version to keep.
- **Reimport** in the menu of a file reads it again.

A game carries only what it uses: [Export](export.md).
