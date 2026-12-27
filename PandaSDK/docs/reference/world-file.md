# World file

A world is one JSON file: a list of entities that form a tree.

```json
{
    "entities": [
        {
            "id": 3100100001,
            "tagComponent": { "tag": "Player" },
            "relationshipComponent": { "parent": 3100100000, "children": [] },
            "transformComponent": {
                "position": {"x": 0, "y": 0, "z": 0},
                "rotation": {"x": 0, "y": 0, "z": 0, "w": 1},
                "scale": {"x": 1, "y": 1, "z": 1}
            },
            "scriptListComponent": { "scripts": [] },
            "pointLightComponent": { "intensity": 4 }
        }
    ]
}
```

- **These five keys are required.** Any other [component](components.md) is there when its key is; a
  field you leave out takes its default.
- **`id`** is a random number of 32 bits, not 0, unique in the file.
- **One entity is the root**: `"parent": 0`. All the others stand under it.
- **A link has two sides**: `parent` of the child and `children` of the parent. When they differ,
  `parent` wins and the log says so.
- **`rotation`** is a quaternion. Positions are in the space of the parent.
- **`"isStatic": true`** says the entity does not move in the game.
- The order in the file means nothing. The editor always writes the same one, so a diff is small.

## Scripts

```json
"scriptListComponent": {
    "scripts": [{
        "name": "Menu",
        "scriptFields": [
            { "name": "delay", "fieldId": 2117805770, "type": 1, "value": 0.5 },
            { "name": "levels", "fieldId": 37856845, "type": 5, "value": [3100002001, 3100002002] }
        ]
    }]
}
```

- Take `fieldId` and the type from `.Panda/scripts-manifest.json`, which the editor writes when it loads
  the scripts.
- `type`: 0 integer, 1 float, 2 entity, 3 texture, 4 material, 5 world, 6 font, 7 mesh, 8 an asset of a
  module.
- `value`: a number, the id of an entity or of an [asset](assets.md); an array for a list.
- **Write every field.** One that is not here is zero in the game, whatever the code says.

## Editing by hand

- The editor takes the change when it comes to the front, an agent asks for it with `reload`.
- Broken JSON is an error in Output; the open world stays as it is.
- An unknown component is kept. A value of a wrong shape leaves the entity without the component, and
  the log says so.
- The quickest sample of a component: make it in the editor and copy its values as text.
- <kbd>⌘C</kbd> in the tree copies entities as a piece of this file, and <kbd>⌘V</kbd> takes any text of that
  shape: written by hand, or a whole world.
- Another world inside this one is a short entry of its own: [Placed worlds](placed-worlds.md).
