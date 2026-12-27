# glTF models

Export a `.gltf` into `Assets/`. Export it again and the model in the engine follows.

- **Textures** are imported by their roles.
- **Materials** become `<material>.mat` next to the model. Models of one folder share a material of the
  same name.
- What you change in such a `.mat` stays at the next import.
- The model in a world is an entity with an entity for every node under it. A field of a script that
  takes a model is a `MeshHandle`.

## The `panda` object

A tool may say more about a material, in its `extras`:

```json
"extras": { "panda": {
    "shader": 59,
    "parent": "crown.mat",
    "fields": { "translucency": 0.35, "seasonColorA": [0.86, 0.68, 0.12, 1], "leafMapTexture": "oak_leaves.png" }
} }
```

| | |
|---|---|
| `shader` | the id of a built-in shader, as in a [material](materials.md) |
| `fields` | its fields: a number, four numbers, or a picture next to the model, read without compression or smoothing |
| `parent` | a `.mat` with what several models share |

What the file names follows the file at every import. What it does not name is yours.
