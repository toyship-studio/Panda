---
name: panda-assets
description: Adding assets (textures, glTF meshes, worlds) and editing .mat materials in a Panda project. Use when working with content.
---

# Assets and materials

## Adding an asset

Put the file into `Assets/` — the registry is maintained by the EDITOR: it registers new files
when the project is opened or rescanned and assigns ids, keeping each id in a `<file>.pmeta`
sidecar next to the asset file. Do not edit the sidecars by hand. If the id of a new file is
needed right away and the editor has not rescanned yet, ask the user (the registry is updated and
the id appears in the file's `.pmeta`).

- Textures: `.png/.jpg`. sRGB (color) by default; DATA maps (normal, roughness, noise) need sRGB
  switched off — ask the user to toggle it in the texture inspector.
- Meshes: `.gltf` (+ `.bin` and textures next to it). For every glTF material the editor creates
  `<name>.mat` next to the mesh; meshes of one folder share materials by name.
- Worlds: `.world` (see panda-world-editing).

## Editing a material (.mat)

JSON `{"shader": 17, "inputs": [{"name","type","value"}]}`; `type`: 0 float, 1 uint, 2 vec4,
3 texture (value — asset id, 0 = empty), 4 color (value — {x,y,z,w}).

- `shader` — the asset id of the material's shader: built in (17 PBR, 11 Lit, 9 Unlit) or a shader
  of the project (the `id` of its `.pmeta`); without `shader` the material is PBR.
- Edit the values freely; the SET and the ORDER of the fields are the shader's contract, do not
  change them.
- `parent` (optional) — the asset id of another material: this one takes from it every field it
  does not list (same name and type), so a file with a parent lists only its own values. Add a
  field to override it, remove it to take the parent's value again.
- Create a new material in the editor (choosing a shader fills in the field template); to change
  the shader, choose it in the material's tab — the fields follow it.
- The sky of a world is a material named by `skyComponent.material`, on a sky shader
  (`panda/sky.hlsli`; `.Panda/sdk/docs/reference/sky-shaders.md`). The project's sky is
  `Assets/Sky` (a gradient that follows the sun); a photograph of the sky is a material of the
  built-in shader Sky Picture (2) with `picture` and `exposure`.

After the edits, call the `reload` tool of the editor (its MCP server; without it ask the user
to look at the editor — in front, it takes the changes by itself): the editor rereads the changed
files. `logs` has the import and shader errors, `screenshot` shows the result. More details:
`.Panda/sdk/docs/reference/assets.md`, `materials.md`, `gltf.md`.
