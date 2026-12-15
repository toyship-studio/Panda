---
name: panda-world-editing
description: Editing Panda worlds (.world) as text — adding/changing entities and components, hierarchy, ids. Use for any change to a scene/level.
---

# Editing .world

A world is JSON (`Assets/**.world`). Edit it directly, then call the `reload` tool of the
editor (its MCP server; without it ask the user to look at the editor — in front, it takes the
changes by itself) — the editor
synchronizes with the disk (rereads changed assets/scripts/world); broken JSON is safe (an error
in the log, the current world is not touched). Look at the result with `screenshot`: the `world`
view through the editor camera (`camera` places it), the `game` view through the main camera of
the world.

## Minimal entity

A world's entities form ONE tree: one root (`"parent": 0`), everything else under it. A new
entity goes under the root (here `2323607595`, the root of the starter world `Assets/world.world`;
in another world, its own root) or deeper — never beside the root.

```json
{
    "id": 2847561930,
    "tagComponent": { "tag": "MyEntity" },
    "relationshipComponent": { "parent": 2323607595, "children": [] },
    "transformComponent": {
        "position": {"x":0,"y":0,"z":0},
        "rotation": {"x":0,"y":0,"z":0,"w":1},
        "scale": {"x":1,"y":1,"z":1}
    },
    "scriptListComponent": { "scripts": [] }
}
```

## Rules

- `id` — a random uint32, unique within the file, not 0. Generate it and check with grep.
- `rotation` — a quaternion (identity = 0,0,0,1), not Euler angles.
- The hierarchy is two-sided: the parent's `children` AND the child's `parent` (add the new id
  to the `children` of the root too). `parent: 0` is the root of the world, one per file (a file
  with several is read with a root made for them, and the editor reports it). The positions of
  children are in the parent's local space.
- Optional components (camera, light, meshes, physics...) are just keys next to the others; the
  full list and the exact fields: PandaSDK `docs/world-format.md` and
  `Panda/include/Panda/Serialization/ComponentDtos.hpp`. For an unfamiliar component, build it
  once in the editor, save the world and use the JSON as a sample.
- References to assets (mesh, texture, world) are ids from the assets' `.pmeta` sidecars
  (`<file>.pmeta` next to the asset file, key `id`).

## Worlds placed in worlds

Any world (`Assets/**.world`) can be placed in another one — a lamp in a street, a car in a
level. A world places another with one entry:

```json
{
    "id": 4100100001,
    "world": 3100002001,
    "relationshipComponent": { "parent": 2323607595, "children": [] },
    "tagComponent": { "tag": "Hall Lamp" },
    "transformComponent": { "position": {"x":3,"y":0,"z":1}, "rotation": {"x":0,"y":0,"z":0,"w":1} },
    "overrides": [ { "entity": 78, "pointLightComponent": { "intensity": 20 } } ]
}
```

- `world` — the asset id from the placed world's `.pmeta`; `id` — a new id for the instance (the
  root of the placed world, placed here).
- The entry holds only what this instance has of its own: component keys for the root,
  `overrides` (by `entity` — the id in the placed world's file) for the entities under it, only
  the fields that differ. The name (`tagComponent`), `position` and `rotation` are the
  instance's own: always written.
- Edit the placed world's file to change every instance; edit the entry to change one. An entity
  whose `parent` is an entity of an instance is an addition to that instance alone.
- Do not copy the entities of a placed world into this one: the editor expands the entry when it
  reads the file. A world is never placed in itself, nor in a world it holds. Details: PandaSDK
  `docs/world-format.md` ("Worlds placed in worlds") and `docs/instances.md`.
