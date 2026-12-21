# The `.world` format

A world is a single JSON file (the Rain codec) that can be read and edited entirely as text.
After an edit outside the editor there is nothing to press: when PandaEditor is the application
in front it takes what changed on disk by itself — changed assets, the script bundle and the
world (by mtime; whatever has not changed is left alone). Broken JSON is safe: the editor
shows an error and does not touch the current world.

## Top-level structure

```json
{
    "entities": [ { ... }, ... ]
}
```

A world file is its entities and nothing else, and **they form one tree**: one entity is the
root of the world (`"parent": 0`), every other one stands under it. The root is the world as a
whole — what another world places when it places this one ([Worlds in worlds](instances.md)).
A file with several entities at the top, or with none, is still read: the world gets a root made
for them, named after the file, the log says so, and the next save writes it — a tool that
writes a world writes the root itself.

What a world looks like is components of its entities: the sky (`skyComponent`: its material, the ambient light, the fog), the sun
(`directionalLightComponent`: its light and its shadows), the camera (`cameraComponent`: its
exposure, bloom, ambient occlusion), the wind (`windComponent`), the time of the year
(`seasonComponent`). What a frame of it may cost —
the maps of the shadows, the budget of the ambient occlusion, the distances of the terrain — is
the same for every world of the game and lives in `.Panda/project.json` (see "The project files"
below).

A single component has the same text outside a world file: an object with the name of its type
as the key, `{"pointLightComponent": {"color": {...}, "intensity": 10.0, ...}}`. Copy Values in
the menu of a component section of the editor puts it on the clipboard and Paste Values reads
it — into another entity, another world, another project.

### The main one of a kind

A world uses one camera, one sun, one sky and one wind: of each of these kinds the component with
`"isMain": true` is the one it uses, the others are spares (a sky of the night a script makes the
main one, the camera of a cutscene). A world without a main sky is lit by its lamps and its sun
alone, against black; without a main sun it has no sunlight and no cascaded shadows; without a
main wind it is calm; without a main camera the game has nothing to look through.

**A component of such a kind written without `isMain` is the main one** — so a second camera, sun,
sky or wind added to a file by hand needs `"isMain": false`. Two that say `true` (or say nothing)
are a mistake: the editor and the game name them in a warning when the world is read (`World: 2
entities have a main cameraComponent …`), the world uses one of them, and which one is not a rule
to count on. The editor itself never makes two: a component added next to the main one comes as a
spare, and so does a copy — a duplicate, a paste, an instance of a world; Main in its section
makes it the main one and the others spares, in one step of Undo.

- `skyComponent` — `isMain`; `material` (the id of the material of the sky — its shader is a sky
  shader, `docs/shaders.md`, "Sky shaders": it draws the sky, and the lit shaders take the light
  of the sky from what it draws; 0 — the default sky, a studio picture; a photograph of the sky
  is a material of the built-in shader Sky Picture with its `picture`); `ambientColor`,
  `ambientIntensity` (a flat light from everywhere added on top, white × 0.12); `fog` —
  `enabled` (false), `density` (the light a meter
  of air takes away at `baseHeight`: 0.002 — a hazy day, 0.01 — a misty one, 0.1 — a thick fog),
  `heightFalloff` (every this many meters up the density halves; 0 — the same at every height),
  `baseHeight` (m), `startDistance` (m), `maxOpacity` (0–1), `tint` (multiplies the light the fog
  takes from the sky), `sunScatter` (the glow around the sun, 0 — none), `affectSky`.
- `directionalLightComponent` — `isMain`, `color`, `intensity`, `isEnabled`, `castShadows`,
  `shadowStrength` (0 — no shadow, 1 — the sun does not reach a shadowed point at all),
  `shadowSoftness` (the angular radius of the sun in degrees: the edge of a shadow widens with the
  distance from its caster; 0 — a fixed filter of a few texels, 1.5).
- `cameraComponent` — `isMain`, the projection (`camera`), the look of the frame (`exposure`,
  `tonemap`, `bloomEnabled`, the auto exposure, `antialiasing`, `postprocessing`) and
  `ambientOcclusion` (true), `ambientOcclusionRadius` (how far an occluder reaches, m, 0.6),
  `ambientOcclusionIntensity` (1) — the screen-space ambient occlusion of the `ssao` feature.
- `windComponent` — `isMain`, `strength` (0–1, 0.25), `speed` (1.6), `gustiness` (0–1, 0.6),
  `directionDegrees` (where it blows to in the ground plane, 0 — along +X).
- `seasonComponent` — `isMain`, `year` (0.25): where in its year the world is — 0 spring begins,
  0.25 summer, 0.5 autumn, 0.75 winter, and round again. The foliage whose material is seasonal
  (the Vegetation Crown shader) opens, turns and drops its leaves by it. A world without the
  component stays in summer. In a Terrain material, `grassSeason` (vec4) optionally sets the
  start and end of green-up, then the start and end of drying, in the same units.
  Use two ordered, non-overlapping intervals of positive length, or four zeros to disable.
  `dryGrassColor` (color) gives the dormant tint and its maximum strength (alpha) to both
  grass kinds and the distant field. `farGrassContrast` (float, 0–1, default 0) controls
  the detail of the distant grass independently of the season.

Every field is optional: what is missing takes the default (`Panda/include/Panda/GameLogic/
Components/BaseComponents.hpp`).

## Entity

The required keys are `id`, `tagComponent`, `relationshipComponent`, `transformComponent`,
`scriptListComponent`. The other components are optional: no key = no component.

```json
{
    "id": 3100100001,
    "tagComponent": { "tag": "Player" },
    "relationshipComponent": { "parent": 0, "children": [3100100002] },
    "transformComponent": {
        "position": {"x":0,"y":0,"z":0},
        "rotation": {"x":0,"y":0,"z":0,"w":1},
        "scale": {"x":1,"y":1,"z":1}
    },
    "scriptListComponent": { "scripts": [] }
}
```

The optional entity key `isStatic` (bool, `false` by default) is the static tag: the transform
and the mesh do not change in Play; edits in the editor are legal. The tag is meant for engine
systems (the occlusion volume first, later physics and batching); children do not inherit the
flag automatically, the editor asks and sets it on each of them.

Invariants:
- **`id` is a random uint32**, unique within the file, not 0. For a new entity generate a
  random number and check that it is unique in the file. Do not reuse the ids of deleted entities.
  A file that gives one id to two entities, or none to one, is still read — the entity gets an
  id of its own, what names the id means the first one — and the log says which entity to fix.
- **`rotation` is a quaternion** (x, y, z, w), not Euler angles. Identity = (0,0,0,1).
- `relationshipComponent`: `parent: 0` is the root (one per file); `children` lists the ids of the children, and
  the children's `parent` points to the parent — **both sides are kept consistent by hand**.
  The engine writes only the entities of the file into `children`. On load the `parent` field
  is the truth: an id without an entity leaves the lists, an entity its parent does not list is
  added, an unknown or cyclic parent puts the entity at the top, each with a warning in the log
  (and the world then gets a root made for its entities at the top, as above).
- The positions of children are in the parent's local space.
- **The order of the entities in the file means nothing.** The Hierarchy shows the children of
  an entity the ones with children first, then by name; the editor
  writes the file in that order, an entity and then everything under it. So a world saved twice
  is the same text, an edit is a small diff, and an entity added by hand anywhere in the array
  finds its place on the next save.

## Optional components (keys)

`cameraComponent`, `directionalLightComponent`, `pointLightComponent`,
`spriteRendererComponent`, `importedSubmeshComponent` (a mesh: `importedMesh` — asset id,
`overrideMaterial`, `submeshIndex`, `primitiveIndex`), `skyComponent`, `windComponent`,
`seasonComponent`, `primitiveMeshComponent`, `terrainComponent`,
`particleEmitterComponent`, `rigidbody2dComponent`, `boxCollider2dComponent`,
`rigidbody3dComponent`, `boxCollider3dComponent`, `sphereCollider3dComponent`,
`capsuleCollider3dComponent`, `meshCollider3dComponent`, `revoluteJoint2dComponent`,
`distanceJoint2dComponent`, `revoluteJoint3dComponent`, `sphericalJoint3dComponent`,
`wheelJoint3dComponent`, `weldJoint3dComponent`, `prismaticJoint3dComponent`,
`distanceJoint3dComponent`, `filterJoint3dComponent`, `motorJoint3dComponent`,
`audioSourceComponent`, `audioListenerComponent` (the keys from `rigidbody2dComponent` to
`motorJoint3dComponent` belong to the Physics module, `terrainComponent` to the Terrain module, the
emitter to the Particles module, the audio ones to the Audio module; a key of a module that is
not in the game is kept as it is).

A joint sits on one entity and names the other in `connectedEntity`; both need a rigid body of
their own. The anchor and the axes are in the local space of the entity that carries the joint,
and the joint fixes the pose the two bodies have when it is created. `wheelJoint3dComponent`
sits on the WHEEL and names the chassis. `collideConnected` (false by default) lets the two
bodies collide with each other.

An entity with a rigid body may be a child of any entity, another body included (the wheels of a
car under its chassis). In the simulation every body moves on its own and only a joint holds two
bodies together; the hierarchy makes them one object for the rest: moving the parent from a
script or in the editor moves the bodies under it. A collider on an entity WITHOUT a rigid body
joins the body of the nearest entity above it that has one (a compound body: a cabinet is one
`rigidbody3dComponent` on the cabinet entity and a `boxCollider3dComponent` on each board under
it); such an entity carries no joint.

`pointLightComponent` is a lamp: `color`, `intensity` (its light at 1 m; it falls with the square
of the distance), `radius` (where it reaches zero), `isEnabled`, and for a spot `coneAngle` (the
full angle of the cone in degrees; 0 — the lamp shines all around) with `coneSoftness` (0..1, the
share of the cone that fades to its edge), and `castShadows` (false by default: a spot that casts
costs one more pass over the world every frame, a point light six; eight such passes per frame at
most, the lamps nearest to the camera first). A spot shines along the −Z of its entity, like a
`directionalLightComponent` (`color`, `intensity` — what a white surface facing the sun sends
back, `isEnabled`, `castShadows`).

`cameraComponent` also holds the look of its frame: `bloomEnabled` / `bloomIntensity` /
`bloomRadius`, `autoExposureEnabled` with its `autoExposureKey` / `Speed` / `Min` / `Max`,
`exposure` (a compensation in stops, 0 by default), `tonemap` (`"agx"` — the default, `"aces"`,
`"neutral"`, `"reinhard"`, `"none"`), `antialiasing` (true by default), `postprocessing` (the id
of a `.postfx` chain) with `postprocessingEnabled`. A glTF asset placed in a world is an entity
named after the file, under it an entity per node of the glTF scene with the node's transform,
and under a node with a mesh one entity per primitive with an `importedSubmeshComponent`
(`submeshIndex` — the index of the mesh in the glTF, `primitiveIndex`).

The exact fields of the core components are in
`Panda/include/Panda/Serialization/ComponentDtos.hpp` (C++ field name = JSON key); module
components keep their DTOs in the module
(`Modules/Terrain/engine/include/Panda/Terrain/TerrainDtos.hpp`,
`Modules/Particles/engine/include/Panda/Particles/ParticleDtos.hpp`,
`Modules/Audio/engine/include/Panda/Audio/AudioDtos.hpp`: `audioSourceComponent` is `{clip` — the
id of an audio asset, `bus` — "master" / "music" / "sfx" / "ui", `volume`, `pitch`, `loop`,
`playOnStart`, `spatial`, `minDistance`, `maxDistance`, `attenuation` — 0 none, 1 inverse,
2 linear, 3 exponential, `dopplerFactor}`; `audioListenerComponent` is `true`). The reliable practical way: build
the component you need in the editor once, save the world and use the resulting JSON as a sample.
A key is the name of a component type in the engine registry (`terrainComponent` — the
Terrain module, `particleEmitterComponent` — the Particles module); a
key whose type is absent (the module is not loaded) survives load and save as is. A value the
engine cannot read — a field of another type or shape than the format has: an object where the
format has an array, as the `gravity` `[x, y, z]` of a particle emitter — leaves the entity
without the component, and the log says so (`Component "…": its value is not read`).

## Worlds placed in worlds

Any world can be placed in another one ([Worlds in worlds](instances.md)): a lamp in a street, a
street in a city. A world places another one by an entry in its `entities` that names it:

```json
{
    "id": 4100100001,
    "world": 3100002001,
    "relationshipComponent": { "parent": 4100100000, "children": [] },
    "tagComponent": { "tag": "Red Lamp" },
    "transformComponent": { "position": {"x": 3, "y": 0, "z": 1}, "rotation": {"x": 0, "y": 0, "z": 0, "w": 1} },
    "overrides": [
        { "entity": 78, "pointLightComponent": { "color": {"x": 1, "y": 0.1, "z": 0.1, "w": 1}, "intensity": 20 } },
        { "entity": [90, 12], "scriptListComponent": { "scripts": { "Wheel": { "scriptFields": { "grip": { "value": 0.8 } } } } } },
        { "entity": 79, "removed": true },
        { "entity": 80, "parent": 4100100005 }
    ]
}
```

- `id` — the id of the root entity of the instance, like the id of any entity of the file. The
  instance is the root of the placed world, placed here with everything under it.
- `world` — the id of the placed world asset (the `id` of its `.pmeta`).
- `relationshipComponent` — where the instance stands in the hierarchy of the file: its `parent`,
  and in `children` the entities of the file that stand under its root (an entity added to the
  instance). The entities of the placed world are not listed anywhere.
- **The other keys are what the root of the instance differs in from the root of the placed
  world**, written as the same component objects, with only what differs in them. `overrides`
  says the same for the entities under the root: `entity` is the id of the entity **in the file
  of the placed world** — for an entity of a world nested in that world, the ids on the way down:
  the id of the nested instance in that file, then the id in its own world.
- What "differs" is, key by key:
  - a key replaces the value of the placed world, a key it does not have adds it — a whole
    component under its key adds the component —, and `null` removes it
    (`"pointLightComponent": null`: this instance has no light);
  - a vector, a quaternion or a color (an object of `x`, `y`, `z`, `w`) is one value: written
    whole;
  - a list of things that have different `name`s — the `scripts` of an entity, the
    `scriptFields` of a script — is written as an object by name, so one field of one script
    is `{"scripts": {"Wheel": {"scriptFields": {"grip": {"value": 0.8}}}}}`; any other list is
    one value;
- `"removed": true` — the instance has no such entity, nor what stands under it.
  `"parent": <id>` — the entity stands under another entity of the file than its world says
  (an entity of the file or of an instance, by its id in this world).
- An entity of the file — or the entry of another instance — whose `parent` is an entity of an
  instance is an **addition** to that instance: the instance differs from its world by it, and
  an Apply puts it into that world.
- What the root is called and where it stands are the instance's own: write its name
  (`tagComponent`), its `position` and its `rotation` always. They never follow the root of the
  placed world — a world that renames its root does not rename its instances — and the editor
  does not count them as a difference; the scale follows the placed world, unless the entry has
  one. (An entry without them is read with those of the placed world; the editor writes them at
  the next save.)
- An entry with nothing but `id`, `world`, `relationshipComponent`, the name and the place is
  the placed world as it is. The editor writes only what differs — it compares the instance with
  its world at every save — so a value set back to what the world has leaves the file.

**The ids of the entities of an instance.** Only the root has an id in the file. Every other
entity of the instance has the id **derived** from the id of the root and the id the entity has
in the placed world — the same in the editor, in a cooked game and on every machine:

```python
def derived_id(instance, source):       # both are the uint32 ids
    x = (instance << 32) | source
    x ^= x >> 33; x = (x * 0xff51afd7ed558ccd) & 0xffffffffffffffff
    x ^= x >> 33; x = (x * 0xc4ceb9fe1a85ec53) & 0xffffffffffffffff
    x ^= x >> 33
    return (x & 0xffffffff) or 1
```

For an entity of a nested world `source` is the id it has in the outer world — itself derived
the same way from the id of the nested instance there. This number is what names an entity of an
instance from outside: the `parent` of an entity added under it, an entity field of a script,
the `connectedEntity` of a joint. The editor shows these ids nowhere special — a reference set in
the editor is written for you; by hand, compute it. (A derived id that is taken — two random
32-bit numbers have met — is derived again from itself and 1, 2, …; the instances of a file are
taken in the order of their ids.)

**References inside a placed world.** A field that names another entity of the same world (a
wheel that names its chassis) holds, in its file, the id that entity has there. Every instance
gets it pointing at its own entity. The same in an override: an id of the placed world means the
entity of this instance.

An instance of a world the project does not have is kept as it is: the world shows one entity
named "Missing World" in its place, and the entry is written back unchanged. A world that holds
itself, directly or through another, is read with that instance left out and an error in the
log.

## Scripts on an entity

```json
"scriptListComponent": {
    "scripts": [
        {
            "name": "ClawnDashMenu",
            "scriptFields": [
                { "name": "level1", "fieldId": 2117805770, "type": 5, "value": 3100002001 }
            ]
        }
    ]
}
```

- `name` — the name of the script's C++ class (`REGISTER_SCRIPT`).
- `fieldId` and `type` — **take them from `.Panda/scripts-manifest.json`** (see scripting.md),
  do not compute them by hand.
- `type`: 0 integer, 1 float, 2 entity, 3 texture, 4 material, 5 world, 6 font, 7 mesh, 8 asset
  (an asset of a kind a module brings: an audio clip — the manifest names the kind in `kind`).
  `value` for entity — the id of an entity of this world; for texture/material/world/font/mesh/
  asset — an asset id from the registry (see assets.md; a world a script places is a field of
  the type world: `WorldAPI::instantiate`, scripting.md); for
  integer/float — a number.
- A list field (`"list": true` in the manifest, a `std::vector` in the class) has an array in
  `value`, of values of its `type`: `{ "name": "levels", "fieldId": 37856845, "type": 5,
  "value": [3100002001, 3100002002] }`. An empty list is `[]`.
- **List every field of the script.** The engine takes all field values from the world: a field
  that is not listed gets zero (0, 0.0, no reference, an empty list) when Play starts, and the initializer
  written in the C++ class is not used.

## The project files

`.Panda/project.json` is the project scope of the same settings model: one JSON object, in
version control:

```json
{
    "name": "MyGame",
    "startWorld": "Assets/world.world",
    "shaderFeatures": ["lights", "lamps", "shadows", "environment"],
    "disabledModules": ["dev.pandaengine.terrain"],
    "mcp": { "enabled": true, "port": 7717 },
    "shadows": { "cascadeCount": 2, "tileSize": 2048, "distance": 60 },
    "ambientOcclusion": { "slices": 3, "steps": 4, "fullResolution": false },
    "occlusionVolume": { "aoStrength": 0.8 },
    "terrain": { "drawDistance": 0 },
    "flora": { "grass": 80 }
}
```

- `name` — the name of the project: the editor calls the project so, and the files that come
  from it are called so — the folder of the scripts `Scripts/<name>` and the library they
  build, the game the export builds, the folder the game keeps its saves in. No path is
  written: they follow from the name, and the folder of the project may be called anything. A
  folder whose `project.json` has no `name` is not opened as a project.
- `startWorld` — the world the game starts in, relative to the project with forward slashes
  (see [Exporting a game](export.md)).
- `shaderFeatures` — the shader features the project enables (see `shaders.md`); without the
  key every feature is on.
- `disabledModules` — the ids of the modules of the distribution the project switches off;
  every other module is on.
- `mcp` — `enabled`, `port`: the MCP server of the editor for this project (see
  `zed-and-agents.md`).

What a frame may cost, the same for every world of the game (the export gives these sections to
the game; every field is optional, what is missing takes the default):

- `shadows` — the maps the shadows are drawn from: `cascadeCount` (the parts the shadow distance
  of the sun is cut into, 1–4, 3), `tileSize` (the side of the map of a cascade, texels, 1024),
  `distance` (how far from the camera the sun casts shadows, m, 100), `lampTileSize` (the side of
  the map of a lamp that casts shadows, 512), and the offsets against the stripes a surface casts
  on itself, in texels of a map: `slopeBias` (2), `normalOffset` (1), `receiverBias` (0.5).
- `ambientOcclusion` — what the screen-space ambient occlusion may cost: `slices` (directions
  around a pixel, 1–8, 3), `steps` (depth samples along a direction each way, 1–12, 4),
  `fullResolution` (the resolution of the frame instead of half of it, false). The Quality list
  of the editor is a name for a set of the three.
- `occlusionVolume` — how the vegetation darkens the light under it (`aoStrength`,
  `sunStrengthNear`, `sunStrengthFar`, `extinction`, `surfaceOffset`, `contrast`) and how fine and
  how wide the volume around the camera is (`cellSize`, m; `windowChunks`, 2–8). A world without
  plants has no volume.
- The Terrain module: `terrain` — LOD and draw distances in meters and the widths of the tile
  rings in columns (`lod1` 120, `lod2` 240, `drawDistance` 0 — no limit, `ring2Width` 4,
  `ring3Width` 16, `ring4Width` 32); `flora` — flora distances in meters (`grass` 80,
  `grassDissolve` 0, `tree` 80, `imposter` 4000).

Modules may add sections of their own; a section whose module is absent is preserved.

`.Panda/session.json` is the state of the last editor session (`worlds`: the world files that
were open, in tab order, each with the pose of the editor camera; `activeWorld`: the one that
was in front; `exportTarget` and `exportConfiguration`: what the Export window was last set
to); it is not in version control and may be deleted at any time — the project then opens
with no world, and you open one from the Content Browser.

The editor's own settings (`settings.json`, the editor scope: the viewport display options, the
theme, the sections of the modules) and its session live in the user data directory, not in the
project: macOS `~/Library/Application Support/Panda`, Windows `%APPDATA%/Panda`, Linux
`$XDG_DATA_HOME/Panda` or `~/.local/share/Panda`.
