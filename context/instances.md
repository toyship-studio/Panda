# Worlds placed in worlds

Any world file can be placed in another world, any number of times, and follows its file except in what
it was given of its own. There is one kind of file, the world, and no second format for parts. Code:
`Panda/Instances`, `Panda/Assets/WorldAsset`, `Panda/Renderer/InstancedModel`. The format of the file and
the formula of the ids: `PandaSDK/docs/reference/placed-worlds.md`.

## The model

- **In a file an instance is one entry**: the id of its root, the world, and what differs.
- **In memory it is plain entities** with a mark of where they came from (`InstanceComponent`). So the
  renderer, the physics, the scripts and the history know nothing of instances.
- Two functions over JSON turn one into the other: `Instances::expand` and `Instances::collapse`.
- **A game has no instances.** The cook writes worlds expanded, as plain entities, without the marks.
- **Differences are kept nowhere.** They are found when the file is written, so a value set back to what
  the placed world has is no difference.

## One root

- A world file has one root, and an instance is that root placed somewhere. The root is not deleted,
  duplicated or moved out.
- A file with several entities at the top gets a root when it is read, with a warning. The id of that root
  follows from its name, so every reader of the file makes the same one.

## What differs

- The patch of an entity goes key by key; `null` takes a component off. A vector is one value. An array
  whose objects have different names is compared by name, any other as a whole.
- **The name, the position and the rotation of a root are its own.** They are always written and are no
  difference: Apply does not take them, Revert does not give them back. The scale follows the world.
- An entity put under an entity of an instance is an **addition**: a difference like any other.
- A placed world the project does not have stays in the file as it was read ("Missing World").
- A world that would hold itself is refused, when it is placed and when it is read.

## Ids

- Only the root has an id in the file. The others are derived from it and from the id in the placed world
  (`derivedEntityId`), so a reference into an instance is the same number on every machine, and two
  players of a game agree on it.
- A taken id is mixed again; the order of ids decides, so the outcome never depends on the order of
  reading.
- A component names its fields that hold entities (`ComponentType::entityRefs`). Copies point at their own
  parts by it: an instance, a duplicate, a paste.

## Templates

- The template of a world is its `WorldAsset`: a `World` with the entities of the file, read when it is
  first asked for. The editor reads the `.world`, the game the cooked `.pworld`.
- The main ones of a placed world — a sky, a sun, a camera — come as spares (`World::joinAsSpares`).

## Revert, Apply and a changed world

- One instance is one text: `entryOf(root)` is what a save would write, `setEntry(root, entry)` brings the
  live entities to it in place, with their ids. Revert at any grain is a command of two texts.
- `strip` takes places out of an entry. Revert uses it for its scope, Apply Forced for every other instance
  of the project.
- **Apply writes the placed file**, so it is not an undo step. Additions become entities of that world and
  get the ids of parts here, so the history of the document starts again.
- `Instances::worldChanged`: a world saved, changed on disk or applied to reaches the open documents at
  once. Files that are not open need nothing: they hold the difference.

## In the editor

- Every world is opened, played and saved alone, a lamp like a level. Play from Start World plays the game
  while a part is open. It shows the part as it was saved, and the log names the parts with unsaved edits.
- A project without a start world takes by itself only a world with a main camera.
- The icon of a file says what it is: the start world, a world with a camera, a part.
- What differs is marked in the form by the field a row names (`PropertyRow::field`): one pass over the
  rows gives both "mixed" and "differs".

### The stage

A world without a main sky is shown under the studio sky of the editor (`WorldView::setStageSky`), so a
lamp is lit while it is edited. Through a main camera the Game view shows it as the game does: without a
sky.

## Copies that are not entities

The particles of an emitter and the trees of a terrain layer place a world thousands of times. They make
no entities.

- **`InstancedModel`** is the look of a world: its meshes, each with its place under the root. A system
  gives one stream of matrices per place. `stamp()` changes when the world is read again.
- **`ComponentType::copies`** is what else of a world works on its copies, as a field of the type of a
  component. The system that places the copies does not know the kinds, and the kinds do not know the
  system. It asks once for the parts of a world (`copyParts`), gives every part groups of places
  (`placeCopies`) and takes them away by a key (`clearCopies`).
- Colliders are shapes of one static body per owner: a hit names the terrain. An emitter becomes a still
  emission that has always gone on, out of step with its neighbors.
- Scripts, lights, bodies, joints, sounds and cameras are not on copies. The editor names them where the
  world is chosen (`leftOutOfCopies`).

## Open items

- Loading the parts of a large location by distance: an instance is the unit it would load.
- A world dropped into the viewport stands where its root says, not under the pointer. The Hierarchy takes
  no drop of a world.
- A blended part of an instanced model is drawn with the opaque meshes. A shader of the project without an
  instanced variant is not drawn as instances.
- A triangle mesh collider costs its triangles per tree: a tree wants a capsule, a box or a convex mesh.
- No animation per copy: a butterfly does not beat its wings.
