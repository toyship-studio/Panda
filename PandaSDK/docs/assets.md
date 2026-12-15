# Assets and the project registry

A project is a folder with `Assets/` (the assets), `Scripts/<ProjectName>/` (C++ scripts),
`Export/` (the build setup of the game) and `.Panda/` (service data: project settings, cooked
data, caches). The name of the project is `name` of `.Panda/project.json` — its scripts folder,
the script library and the game are called so — and the folder of the project may be called
anything: a clone or a copy in a folder of another name builds and plays the same. **The assets of a project are the files of `Assets/`**: a file elsewhere in the
project — a picture of the README, something the Export project built — is not an asset and
gets no sidecar.

## Registry: `.pmeta` sidecars

There is no single registry file. Every asset has a sidecar next to its file, `X.<ext>` →
`X.<ext>.pmeta`: `{"id", "type", "meta"}`. The editor builds the registry in memory by scanning
the `Assets` folder.

- `id` — a random uint32, the stable identity of the asset: worlds (`importedMesh`, script
  fields) and materials (`value` of texture fields) refer to it.
- `type`: 1 TEXTURE, 2 CUBE_MAP, 3 SHADER, 4 MATERIAL, 5 RUNTIME_MESH, 6 IMPORTED_MESH, 7 WORLD,
  8 POSTPROCESSING, 9 TERRAIN (the Terrain module), 11 FONT; a kind a module adds
  has an id of its own (an audio clip).
- `meta` — depends on the type. Texture: `srgb` (role: color true / data false), filters
  (`minFiltering`, `magFiltering`), `numMips`. Mesh: what the import read from the file — its
  materials, each with the material asset of its slot (`materialAssetId`) — and `sourceHash`, the
  mark of the content of the file that import was made from. A world has no `meta`. Paths are
  not stored: an asset is located by where its file lies.

**The editor maintains the registry** (it scans the `Assets` folder: new files are registered and
ids are assigned). The right workflow for an agent: put the file into `Assets/` → the editor
picks it up by itself while the user has it in front, on the `reload` tool and when
the project is opened; the id is then in the sidecar. Do not edit sidecars by hand; if you
really have to, keep ids unique and keep each sidecar next to its file.

## Import by extension

`.png/.jpg/.jpeg` — textures (sRGB by default; for data maps — normal/roughness/noise — switch
sRGB off in the texture inspector). A texture is compressed for the GPU when the editor first
sees it (BC7: a quarter of the video memory, with a small loss); switch Compressed off in the
texture inspector for what must be exact — pixel art, a lookup table, an image of the game UI
that shows banding. `.hdr` — textures with linear data (environment maps), never compressed.
`.gltf` — meshes: textures are imported according to their roles in the glTF spec, and for every
glTF material a file `<material-name>.mat` on the PBR shader is created next to the mesh
(materials are shared by name within a folder — LOD variants of one object share one `.mat`). A
material made before keeps its shader and its values at a reimport, except what the file says
for the engine itself ("glTF import: the `panda` object" below). A model is imported again
when its file says something new: the editor compares the content of the file with the mark in
the sidecar wherever it meets the file — when the project opens, when the file changes on disk,
on `reload` — so a model exported again while the editor was closed arrives like one exported
under its eyes. A file that only got another date is left alone, and an import writes only the
files it changes: a material that is the same already is not touched, and one you moved to a
shader of your project keeps its fields.
Added to a world, a glTF is an entity named after the file with an entity per node of its scene
under it (world-format.md). `.world`, `.mat`, `.hlsl`,
`.postfx`, `.terrain` are registered as is. `.ttf`, `.otf`, `.ttc` — fonts: registered as is (no
`meta`, the file is the asset; the game carries the file as it is), shown in the editor with a
preview of the face; a script takes one through a `FontHandle` field (scripting.md, "Fonts in the
UI"). `.wav`, `.ogg`, `.mp3`, `.flac` — audio clips of the Audio module: registered as is (the
file is the asset; the game carries the file as it is), the tab plays them; a kind of a module has
a hashed `type` id (`AssetKind::idOf("audio")`), not a small number.

A game carries the assets its start world reaches, not everything in `Assets/`: an asset nothing
uses stays in the project ([Exporting a game](export.md)).

## Material `.mat`

JSON: `{"shader": 17, "inputs": [{"name", "type", "value"}]}`. `shader` — the id of the shader
asset: a built-in one (17 PBR, 11 Lit, 9 Unlit) or a shader of the project (the `id` of its
`.pmeta`); a file without `shader` is PBR. `inputs`, `type`: 0 float, 1 uint, 2 vec4,
3 texture (value — asset id, 0 = not set), 4 color (value — {x,y,z,w}, in sRGB). The fields of a
material are those its shader declares: the editor brings a file to them when it loads it — a
field the shader has and the file does not takes its default, a field the shader does not have
is dropped at the next save, the order is the shader's — so a file may name only the fields it
changes, in any order. Writing a shader of your own: [Shaders](shaders.md).

A material may name a parent — `"parent": <the id of another .mat>` — and take from it every
field the two have by the same name and type, whatever their shaders, unless it sets the field
itself. Its file then holds only what it sets: a field it does not name comes from the parent (and
from the parent's parent). In the material tab the Parent row names it; a field the material sets
is marked, and Revert of its context menu hands it back to the parent. Naming a parent keeps the
look — a field equal to what the parent gives is taken from then on — and clearing it copies the
taken values into the material. A parent that would close a circle is refused.

The fields of a material on the built-in PBR shader: `baseColorTexture` / `baseColorFactor`,
`metallicRoughnessTexture` (g — roughness, b — metallic) / `metallicFactor` / `roughnessFactor`,
`normalTexture` / `normalScale`, `occlusionTexture` / `occlusionStrength`, `emissiveTexture` /
`emissiveFactor` / `emissiveIntensity`, `alphaMode` (0 opaque, 1 cut out by `alphaCutoff`,
2 blended), `doubleSided`, `transmissionFactor` (glass, with `alphaMode` 2: 1 — clear, only the
reflections are seen; the roughness frosts it). A blended surface casts no shadow and is drawn
after the opaque ones, far to near.

## glTF import: the `panda` object

A material of a glTF may say what it is in the engine, in its `extras`:

```json
"extras": {"panda": {"shader": 59, "fields": {"translucency": 0.35, "seasonColorA": [0.86, 0.68, 0.12, 1],
                                              "leafMapTexture": "oak_leaves.png"}}}
```

- `shader` — the id of a built-in shader (as a `.mat` names it). The material is made on it, and
  an existing material is moved to it: the tool that wrote the file knows which shader its
  export is for. An id the engine does not have is skipped with a warning.
- `fields` — fields of that shader by name, with the values a `.mat` holds: a number (a float or
  a uint field), four numbers (a vector; a color in sRGB) or the path of a picture next to the
  glTF (a texture field). A name the shader does not have is skipped.
- A picture named here is read by its exact values: the texture is imported linear, not
  compressed, with one level and no filtering — an id map, a lookup table.
- `parent` — a `.mat` the material takes what it does not set from (Material `.mat` above): its
  path relative to the glTF, `"crown.mat"`. A tool that exports variations of one thing writes
  what they share once, into that file, and names it from each of them.
- What the file names follows the file at every reimport; what it does not name stays as the
  user set it in the editor. The roles of the glTF spec (base color, normal, the factors, the
  alpha mode) are imported as for any material, and with a parent they are the material's own.

The tree authoring tool of the studio writes this object for its crowns and grass, and the crown
of a species as the parent of the crowns of its variations; a file without the object imports as
PBR.

## Changes on disk

The editor takes what changes on disk by itself while it is the application in front — at once
then, and when it comes back otherwise; there is no command for it. It rereads from disk
everything that has changed (assets, the script bundle, the world). A file has changed when its
time is not the one the editor last read or wrote: an edit, a checkout — or an older copy put
back with the date it had. A file that has changed AND has unsaved edits in the editor is left
as the editor holds it: saving it asks which version stays. An agent makes the editor take the
files with the `reload` tool, whether the editor is in front or not.
Reimport in the context menu of the Content Browser reads an asset again; of a model it makes
the import again whatever its file says — the fields the file sets go back to its values.
