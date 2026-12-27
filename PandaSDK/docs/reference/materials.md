# Material file

A `.mat` names a shader and gives its fields.

```json
{
    "shader": 17,
    "inputs": [
        { "name": "baseColorFactor", "type": 4, "value": {"x": 0.8, "y": 0.2, "z": 0.1, "w": 1} },
        { "name": "roughnessFactor", "type": 0, "value": 0.4 },
        { "name": "baseColorTexture", "type": 3, "value": 2964693931 }
    ]
}
```

- `shader`: 17 PBR, 11 Lit, 9 Unlit, or the id of a `.hlsl` of the project.
- `type`: 0 float, 1 uint, 2 vec4, 3 texture (an id; 0 is none), 4 color (sRGB).
- Write only the fields you change. The shader says which fields there are: the rest take its defaults,
  unknown ones go at the next save.

## Parent

`"parent": <id of a .mat>` takes every field you do not set from another material. Change the parent and
all its children follow. In the editor: the **Parent** row; a field of your own is marked, **Revert**
hands it back.

## The fields of PBR

| | |
|---|---|
| color | `baseColorTexture`, `baseColorFactor` |
| metal, roughness | `metallicRoughnessTexture` (green is roughness, blue is metal), `metallicFactor`, `roughnessFactor` |
| relief | `normalTexture`, `normalScale` |
| shade in the cracks | `occlusionTexture`, `occlusionStrength` |
| glow | `emissiveTexture`, `emissiveFactor`, `emissiveIntensity` |
| transparency | `alphaMode`: 0 opaque, 1 cut out by `alphaCutoff`, 2 blended |
| glass | `transmissionFactor` with `alphaMode` 2; roughness frosts it |
| leaves, cloth | `doubleSided` |

A blended surface casts no shadow.

## Terrain

The shader Terrain. Its grass follows the `year` of the season:

| | |
|---|---|
| `grassSeason` | when it turns green and when it dries: start, end, start, end, from 0 to 1. Four zeros: always summer |
| `dryGrassColor` | the color of the dry one; its alpha says how much |
| `farGrassContrast` | 0 to 1: how much the far field differs from place to place |
