# Files become assets

Drop a file into `Assets/`. It is in the game's hands at once.

| | |
|---|---|
| pictures | `.png` `.jpg` `.hdr` |
| models | `.gltf` with its materials and textures |
| sounds | `.wav` `.ogg` `.mp3` `.flac` |
| fonts | `.ttf` `.otf` |

Then drag it onto a field of the inspector, or right into the world.

The editor writes a small `.pmeta` next to each file: its id. Keep the two together, in Git as well.
[How assets work](../reference/assets.md).
