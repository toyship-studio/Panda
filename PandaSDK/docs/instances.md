# Worlds in worlds

Any world can be placed in another world, any number of times: a lamp with its bulb and its
shade in a street, the street in a city, an enemy with its body, colliders and scripts in every
level. There is one kind of file for all of it, the `.world`. A placed world is an
**instance**. An instance follows its file: change the world, and every instance of it in every
other world has the change, except where the instance was given something of its own.

**A world has one root**, and everything in it stands under that root. The root is the world as
a whole: an instance of the world is its root, placed somewhere, with everything under it.

## In the editor

**Making one.** In the Content Browser: New → **Empty World** — a world with nothing but its
root, named after its file, open in its tab. File → New → World (⌘N) gives a world to start from:
a camera, a sun, a sky and a sprite under its root. Or from what a world already has: right-click an entity in the
Hierarchy → **Save as World**. The entity with everything under it becomes a world file in the
folder the Content Browser shows, and stands in the world as the first instance of it.

**Editing one.** Every world opens in a tab of the center (a double click on the file, or **Open
World** on any entity of an instance). Its Hierarchy starts at its root: the root cannot be
deleted or duplicated, and what is made or pasted with nothing chosen goes under it. Everything
that edits a world edits it: the gizmo, the inspector, Add Component, scripts, Undo, ⌘S. Any
world can be played — a car or a character is tried alone. A world without a camera of its own is
seen through the camera of the editor — the Game view says so in a note over the frame — and
through that camera a world without a sky stands under the studio sky of the editor, so that a
lamp or a chair is lit while it is made and while it is played alone. A world with a main camera
is shown in the Game view as the game shows it.

The game itself starts in one world — the start world of the project. The editor takes for it
by itself only a world that has a main camera; to choose another, right-click the world in the
Content Browser → **Set as Start World** (or use the Start World row of **Export Game**).

**The icon of a world file says what the world is**, in the Content Browser and on its tab: the
globe with the sign of Play is the start world, the globe a world with a main camera — one a
game can be in —, the dashed cube of an instance a world without one: a part of other worlds.

**Seeing a part in the game.** The small arrow next to Play opens its menu: **Play from Start
World** plays the game from its start, in the tab you are in — edit a lamp, save it, look at it
in the level, press Stop and you are back at the lamp. The game shows the worlds placed in it
as they were saved: with unsaved edits in an open part the log of Play says which.

**Placing one.** Drag the file from the Content Browser into the viewport, or right-click it →
**Add to World**. Duplicate (⌘D) and copy and paste of an instance give instances. A world is not
placed in itself, nor in a world it holds.

**What you see.** In the Hierarchy the entities of an instance are drawn in the accent color,
its root with the sign of an instance: that part of the tree is kept in another file. An entity
you put under an instance — a new one, one dragged there, an instance of another world — is an
**addition**: it is kept in this world's file and looks like an entity of this world, with a `+`
over its icon, and the instance differs from its world by it, with everything under it.

**Giving an instance something of its own.** Edit it like anything else: move a part, change a
field, add or remove a component, delete an entity of it, put an entity under it (an addition).
The form of an entity of an instance says which world it comes from, and marks what differs
from that world — a bar and the accent color on the row of a field, the accent color on the
title of a section, a line in the strip under the name for what has no row (a component or an
entity the instance took off). What is not marked comes from the placed world and will follow
it.

What an instance is called and where it stands — the name, the position and the rotation of
its root — are always its own: they are not marked, Apply does not take them into the placed
world, and a world that renames its root does not rename its instances.

**Taking it back, or giving it to the world.** The strip under the name of an entity of an
instance has **Revert** and **Apply**; on the root they act on the whole instance, on an entity
under it on that entity. The same are in the menu of a component section (for that component)
and in the right-click menu of a marked row (for that field).

- **Revert** — the values of the placed world again; on the root also without its additions. An
  undo step.
- **Apply to …** (the name of the placed world) — what the instance has of its own is written
  into the file of that world: every instance gets it, and this one differs in nothing there any
  more. With the whole instance, the entities it removed leave the world and its additions become
  entities of it — an instance of another world among them is nested in this one from now on.
- **Apply Forced** — the same, and the other instances lose what they have of their own in the
  same places: all of them show the applied value. The files of the project that are not open
  are rewritten for it; the open ones change in memory and wait for Save.

An addition has a strip of its own: what it was added to, **Revert** (it goes out of the
instance) and **Apply** (it alone goes into the placed world). The strip of the root lists the
additions, each with **Remove**.

Apply writes a file, so it is not an undo step; a world with unsaved edits is saved first. An
Apply that makes additions parts of the instance starts the undo history of the world again. An
addition that holds the world it would go into is refused: a world cannot hold itself.

**Unpack Instance** (the Hierarchy menu) cuts the tie: the entities of the instance become plain
entities of the world.

All of it is in the command palette under "Instance" and "World", and so can be given a key
(Keymap).

## A world in a world in a world, and variants

A placed world may hold instances of other worlds: a street lamp that holds the lamp. What the
outer world changes in the inner one is kept in the outer file; a change of the inner world
reaches the outer one and every instance of it.

A **variant** is a world whose root is an instance of another world: Save as World on the root
of an instance makes one. A red lamp that is "the lamp, with a red light" follows the lamp in
everything but the light.

A world cannot hold itself, directly or through another: the editor refuses to place it, and a
file that says so is read with that instance left out and an error in the log.

## From a script

A field of the type `WorldHandle` names a world: drop the file onto the field, or choose it in
its list. `WorldAPI::load` goes to that world; `WorldAPI::instantiate` places it in the running
one:

```cpp
class Gun : public Bamboo::Script {
public:
    Bamboo::WorldHandle bullet; // a world, set in the inspector

    PANDA_FIELDS_BEGIN(Gun)
    PANDA_FIELD(bullet)
    PANDA_FIELDS_END

    void fire(Bamboo::Vec3 muzzle, Bamboo::Quat aim) {
        Bamboo::EntityHandle shot = Bamboo::WorldAPI::instantiate(bullet, muzzle, aim);
        // shot is the root of the new instance: its bodies are in the simulation and its
        // scripts have had their start()
    }
};
```

- `instantiate(world)` — a new instance of the world, at the top of the running world (one root
  is the rule of a world file; a running world is the game's, and what it adds may stand beside
  the root); `instantiate(entity)` — the duplicate of an entity of the running world, next to it.
- `instantiate(…, parent)`, `instantiate(…, position)`, `instantiate(…, position, rotation)`,
  `instantiate(…, parent, position, rotation)` — under a parent, and at a place: the position and
  the rotation of the root in the space of its parent, as `TransformComponentAPI` has them. The
  copy is at its place before its scripts start.
- The copy is whole when the call returns. References between its entities — a script field
  that names another entity of the world, a joint — point at the entities of the copy.
- `WorldAPI::destroyEntity(root)` removes an instance like any entity.

A world a field names is in the exported game (and one an emitter or a tree layer names —
below); one that only stands in other worlds as instances does not need to be — the cook writes
the worlds with their instances already as entities ([Exporting a game](export.md)).

## Many copies without entities: particles and trees

An instance is entities, and a thousand of them is a thousand times the entities of the world —
their scripts, bodies and lights run for each. Their meshes are drawn together: the entities of
one mesh and one material are one draw in each pass of a frame when the material is on a shader
of the engine (a material on a shader of the project draws each of them alone). Two systems place a world many times without making an entity of each copy: they take what they
can place cheaply — its meshes, drawn as instances with one draw call per mesh whatever the
number of copies — and leave the rest of the world alone.

- **A particle** (the Particles module): the **World** of a Particle Emitter. Each particle is
  the meshes of the world with their materials, lit and casting shadows like the meshes of the
  world around it. **Orientation** turns it along its flight, gives it a turn of its own that
  spins, keeps it as the emitter stands or turns it to the camera; the sizes of the emitter
  scale it. A swarm of butterflies, the chips of what broke. A mesh of the world is a part of
  the particle when its material is on the template Lit, PBR, Vegetation Crown or Vegetation
  Grass; a mesh on another shader is left out.
- **A tree of a terrain** (the Terrain module): the **World** of a tree layer, instead of its
  mesh. The root of the world stands on the ground at every point of the layer; far away the
  trees are billboards baked from it. The trees collide: the colliders of the world — a
  capsule on the trunk, a box, a convex mesh — are given to every tree of the layer while the
  game runs; what touches a tree touches the terrain entity. And a Particle Emitter of the world
  emits at every tree, in the editor too — each tree a still emitter that has always played,
  with particles of its own that are not born in step with the others: leaves fall in a forest
  at the cost of one emitter. An emitter that does not play gives the trees nothing.

What such a copy does not have: the scripts, the lights, the sounds and the bodies of the world
— nothing runs for a particle or a tree. The page of a tree layer names what of its world the
trees leave out. A copy that has to live — to be hit, to fall, to think — is made with
`WorldAPI::instantiate`. A change of the world reaches the particles and the trees at once, like
its instances, and an edit of the trees or of the ground under them reaches their colliders and
emitters.

Both are references to an asset like any other: a world an emitter or a terrain names is in the
exported game.

## As text

The format is in [The `.world` format](world-format.md#worlds-placed-in-worlds). In short: a
world file is `entities` that form one tree; an instance in a world is one entry —

```json
{
    "id": 4100100001,
    "world": 3100002001,
    "relationshipComponent": { "parent": 4100100000, "children": [] },
    "tagComponent": { "tag": "Hall Lamp" },
    "transformComponent": { "position": {"x": 3, "y": 0, "z": 1}, "rotation": {"x": 0, "y": 0, "z": 0, "w": 1} },
    "overrides": [
        { "entity": 78, "pointLightComponent": { "intensity": 20 } }
    ]
}
```

— the placed world, what the instance is called and where it stands, and what it differs in.
Nothing of the placed world is copied into this one, so a hundred lamps are a hundred short
entries, and a change of the lamp is a change of one file.
