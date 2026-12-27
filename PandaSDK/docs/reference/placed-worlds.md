# Placed worlds

A world placed in another one is an **instance**: it follows its file, except where it was given
something of its own.

## In the editor

| | |
|---|---|
| **Save as World** | right-click an entity: it becomes a file and its first instance |
| drag the file into the world, **Add to World**, <kbd>⌘D</kbd> | one more instance |
| **Open World** | the file itself, in its tab |
| **Revert** | back to the placed world: a field, a component, an entity, the whole instance |
| **Apply** | give the change to the world, and so to every instance |
| **Apply Forced** | the same, and what the others have of their own there is lost |
| **Unpack Instance** | plain entities, no tie |

- The entities of an instance are drawn in the accent color. What differs is marked; what is not marked
  follows the file.
- The name, the position and the rotation of an instance are its own from the start.
- An entity you put under an instance is an **addition**, with a `+`. It stays in this world until
  you apply it.
- **Save as World** on the root of an instance makes a variant: the lamp, but red.
- A world cannot hold itself.
- Apply writes a file: it is not undone by Undo.

## From a script

```cpp
Bamboo::WorldHandle bullet; // a field

Bamboo::EntityHandle shot = Bamboo::WorldAPI::instantiate(bullet, muzzle, aim);
Bamboo::WorldAPI::destroyEntity(shot);
```

## Thousands of copies

An instance is entities, and each of them costs. Two things place a world without entities:

- a **Particle Emitter** with a World: butterflies, chips;
- a **tree layer** of a terrain with a World: its colliders and emitters work at every tree.

Such a copy is drawn and may collide. It has no scripts, lights or sounds.

## As text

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

- `world` is the id of the world file. Always write the name, the position and the rotation.
- The other keys of the entry are what the root differs in. `overrides` says the same of an entity under
  it: `entity` is its id in the placed file, or the way down through a nested instance, `[90, 12]`.
- Write only what differs. A new key adds a component, `null` removes one.
- A vector, a color and a list are written whole. `scripts` and `scriptFields` are written by name.
- `"removed": true`: this instance has no such entity. `"parent"`: it stands elsewhere.
- An entity whose `parent` is an entity of an instance is an addition to it.
- A world the project does not have shows as "Missing World"; the entry is kept.

**The ids of its entities.** Only the root has an id in the file. To name another one from outside — a
`parent`, a field of a script, a joint — compute it:

```python
def derived_id(instance, source):  # the id of the root, the id in the placed file
    x = (instance << 32) | source
    x ^= x >> 33; x = (x * 0xff51afd7ed558ccd) & 0xffffffffffffffff
    x ^= x >> 33; x = (x * 0xc4ceb9fe1a85ec53) & 0xffffffffffffffff
    x ^= x >> 33
    return (x & 0xffffffff) or 1
```

For a nested instance `source` is itself derived, from the inside out. When two ids meet, the later one is
derived again from itself and 1, 2, …
