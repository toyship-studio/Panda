# Worlds placed in worlds

Any world file can be placed in another world, any number of times — a lamp in a street, a
street in a city, a tree in a forest. A placed world (an instance) follows its file: what the
file changes, every instance gets, except what the instance itself changed. Other engines call
such a part a prefab (Unity) or a scene instanced in a scene (Godot); here there is one kind of
file, the world, and no second format for parts. The user-facing page is
`PandaSDK/docs/instances.md`; the file format is in `PandaSDK/docs/world-format.md`.

## One root

**A world file has one root, and under it any number of entities.** The root is the world as a
whole: an instance of the world is its root placed somewhere, with everything under it. Every
world tab keeps the rule: the tree starts at the root, which cannot be deleted, duplicated or
moved out; what is made, pasted or dropped with nothing chosen goes under it. A new world is
made with a root — File → New World names it "World", Empty World of the Content Browser after
its file.

A file a tool wrote with no entity, or with several at the top, is read with a root made for
it (`Instances::giveOneRoot`), named after the file, with a warning; the world is marked
changed, and the next save writes that root. The id of a made root follows its name (a hash
of the name, then `freeDerivedEntityId`), so every read of the same file — the template of an
instance, the document of the tab, the cook — makes the same root, and the instances of such a
world agree before and after the save that writes it.

## The model in one paragraph

An instance exists in two forms. **In a file** it is one entry: the id of its root, the world
it places, and what it differs in — nothing else of that world is copied into the file. **In
memory** — in a `World` — it is ordinary entities with ordinary components, every one of them
marked with where it came from (`InstanceComponent`). The two forms are turned into one
another when a file is read and written, by two functions over JSON (`Instances::expand`,
`Instances::collapse`). So nothing in the engine that works with a world — the renderer, the
physics, the scripts, the inspector, the undo history, the copy of Play — knows about
instances, and a game carries none of this: the cook writes worlds expanded, as plain
entities.

## Files

- **An instance** — in the `entities` of a world (a world that holds instances of other worlds
  nests them; a world whose root is an instance of another one is its variant):

  ```json
  {
      "id": 4100100001,
      "world": 3100002001,
      "relationshipComponent": { "parent": 4100100000, "children": [] },
      "tagComponent": { "tag": "Hall Lamp" },
      "transformComponent": { "position": {"x": 3, "y": 0, "z": 1}, "rotation": {"x": 0, "y": 0, "z": 0, "w": 1} },
      "overrides": [
          { "entity": 78, "pointLightComponent": { "intensity": 20 } },
          { "entity": [90, 12], "scriptListComponent": { "scripts": { "Wheel": { "scriptFields": { "grip": { "value": 0.8 } } } } } },
          { "entity": 79, "removed": true },
          { "entity": 80, "parent": 78 }
      ]
  }
  ```

  `world` is the id of the placed world asset. The component keys of the entry are what the
  ROOT of the instance differs in from the root of that world; `overrides` says the same for
  the entities under it, each named by its id in the placed file — for an entity of a world
  nested in it, by the ids on the way down (`[id of the nested instance in this world, id in
  its world]`).
- **What differs is a patch of the entity object** — the object a world file would hold for the
  entity, with these rules (`Instances::diff`, `Instances::merge`):
  - an object is compared key by key: a key of the patch replaces or adds, `null` removes (a
    component the instance took off is `"pointLightComponent": null`, one it added is the whole
    component);
  - an object whose keys are among `x`, `y`, `z`, `w` (a vector, a quaternion, a color) is one
    value;
  - an array of objects that all have a `name`, the names different (the scripts of an entity,
    the fields of a script), is compared by name and written in the patch as an object by name;
    any other array is one value.
- `"removed": true` — the instance has no such entity (with everything under it that was not
  moved elsewhere). `"parent": <id>` — it stands under another entity of the world than its
  file says.
- **What the root is called and where it stands are the instance's own**: its name, its
  position and its rotation are always in the entry — first, in that order, so that the lines
  of an entry do not move when a value starts or stops being the one of the placed world — and
  never follow the root of that world. They are not a difference: Apply does not take them,
  Revert does not give them back, the editor does not mark them. The scale of the root follows
  the placed world like any other value. An entry written by hand may leave them out: the
  instance has what the placed world has until the editor saves the file.
- **An addition**: an entity of the file whose `parent` names an entity of an instance — a
  plain entity, or the entry of an instance of another world — is something the instance was
  given in the world (`Instances::additionOf`). The instance differs from its world by it,
  with everything under it, as by an override: it is counted, marked, applied and reverted like
  one.
- A file lists its entries the way a world lists its entities (the order of the Hierarchy), so
  the same world is the same text.

## Ids

The id of the root of an instance is in the file. The id of every other entity of the instance
is **derived** from it: `derivedEntityId(instance, source)`
(`Panda/Instances/InstanceComponent.hpp`) — a fixed 32-bit mix of the id of the root and the id
of the entity in the (expanded) placed world. So an instance costs one id in the file, a
reference to an entity inside an instance (a script field, a joint, the parent of an added
entity) is a number that stays the same on every machine and in every session, and two games
that place the same world under the same root id agree on the ids of its parts. A derived id
that is taken (the chance is that of two random 32-bit ids) is mixed again with the number of
the attempt (`freeDerivedEntityId`); the instances of a file are expanded in the order of their
ids and the entities of a placed world in the order of theirs, so the outcome depends on the
ids alone. `PandaSDK/docs/world-format.md` gives the formula, for a tool that writes a
reference into an instance.

A reference between two entities of one world (a wheel that names its chassis) is written in
its file with its own ids; an instance gets it pointing at its own parts. Which fields of a
component are references to entities, the component type says (`ComponentType::entityRefs`, a
visitor over the ids): the scripts (fields of the type entity) and the joints of the Physics
module do, and so does `InstanceComponent` itself. The same hook makes a duplicate and a paste
point at their own copies.

## In memory

- `InstanceComponent` (`Panda/Instances/InstanceComponent.hpp`) on every entity that came from
  a placed world: `instance` — the id of the root entity of its instance, `source` — its id in
  the expanded placed world, `world` — on a root (of the instance, or of an instance nested in
  it) the placed world asset. An entity whose `instance` is its own id is the root of an
  instance of a file. In the expanded text of a world (what `Instances::expand` gives, what the
  mapper reads) it is the key `instanceLink`; no file of a project holds it.
- **The template** of a world is its `WorldAsset` (`Panda/Assets/WorldAsset.hpp`): a `World`
  that holds the entities of the file, expanded (its nested instances are entities there). It
  is read when it is first asked for (`WorldAsset::world`, `root`) — a level the game goes to
  is not read as a template. The editor's asset handler reads it from the `.world` file
  (`Instances::loadTemplate`), the runtime's from the cooked `.pworld` (`WorldMapper::load`).
- **The look of a placed world**: its main sky, sun, camera, wind and season join the world
  they are placed in as spares, the first of each kind becoming the main one of a world that
  has none (`World::joinAsSpares`, as for any copy).
- **Copies are one operation** (`World::copySubtree`, private): `duplicateEntity`,
  `importEntity` and `instantiate(world, rootId, placement)` all copy a tree of entities —
  new ids, the references between the copied entities pointing at the copies — and settle it
  the same way: placed first (`EntityPlacement`: a parent, a position, a rotation), then, in a
  running world, bodies made and scripts created and started. A copy of an instance is an
  instance; a copy made from a template is one too (in a game the mark is simply not there:
  the cook strips it).

## Authoring (`Panda/Instances/Instances.hpp`, compiled with the editor API only)

The code is in four parts (`Panda/src/Panda/Instances/`, what they share in
`InstancesInternal.hpp`): `InstanceJson` — the JSON a patch is made of and the patch of an
object; `InstanceTemplates` — the templates, a world as its instances are compared with it, and
what follows a world that changed; `InstanceEntries` — an entry ↔ the entities of an instance,
one root, and the files; `Instances` — an instance in a world: what it differs in, Revert,
Apply, making and unpacking one.

- `Instances::load(world, text, rootName)` / `Instances::save(world, root)` — a world from the
  text of its file (with one root) and back; `expand` / `collapse` are the same as text → text.
  Expanding puts the patches of an entry over the entities of the placed world; collapsing
  compares every entity with its source there. **Overrides are not kept anywhere: they are the
  difference, found when the file is written.** A value set back to what the placed world has
  is not an override.
- `Instances::summarize(text, summary)` — what the text of a file says of its world without a
  world being made of it: whether the file holds a main camera (an entity of it is one, or an
  instance of it is made one) and the worlds it places. For what the editor shows of a file it
  has not opened — the icon of a world.
- A world the project does not have (a deleted file): the entry is kept as it was read and
  written back; the world gets a lone entity in its place ("Missing World"). A world that holds
  itself, directly or through another, is refused when it is read — that instance is left out,
  with an error — and the editor refuses to place one (`Instances::dependsOn`), the world on
  screen into itself included.
- **One instance as text**: `Instances::entryOf(root)` is the entry a save would write for a
  live instance, `Instances::setEntry(root, entry)` brings the live instance to an entry in
  place — the ids stay, a part the entry has no more is buried (the undo history may hold it)
  and found again when an entry has it back. Everything that changes an instance as a whole
  goes through this pair: **Revert** at any grain (`entryWithout(root, scope)` — the whole
  instance, an entity, a component, a field by its path; `entryRestoring` for a removed entity)
  is the command `InstanceEntryCommand` holding the two texts, so it is an undo step like any
  edit. The Revert of a whole instance takes its additions out in the same step (a
  `CompositeCommand` with the deletion); an addition alone is reverted by deleting it.
- **One operation takes a difference back** (`strip`, `Instances.cpp`): places — an entity of
  a placed world by its path, and a mask of what of it (`{"pointLightComponent": {"intensity":
  true}}`, `{"*": true}`, `{"removed": true}`, `{"parent": true}`) — are taken out of an entry.
  Revert, Restore and Put Back are places of their scope in the entry of their instance; Apply
  Forced is the places Apply wrote (`Applied::places`) taken out of every other entry of the
  project — the same Revert, at the same places, in each instance. An entry of a world that
  nests the applied one, or is a variant of it, has the place by a longer path
  (`correspondsTo` follows the nested instances and the roots that are instances of a base).
  The name and the place of a root are never taken.
- **What differs, for the editor**: `differenceOf(entity)` — components added, removed and
  changed, the changed ones with the paths of the fields; on the root also the entities the
  instance removed and its additions; `differenceCount(root)`.
- A world that changed — saved in the editor, changed on disk, written by an Apply — reaches
  the open documents at once (`Instances::worldChanged`, through
  `AssetHandlerEditor::worldChanged`): for every instance of it (and of the worlds that nest it)
  the entry is read against the old template, the templates are read again, and the instance
  is brought to its entry over the new one. The dirty flags stay: the files hold the same
  entries. Files that are not open need nothing: they hold the difference.
- **Apply** (`Instances::apply(root, scope, fileText)`) writes the part of the difference the
  scope names into the placed world: the file is loaded into a world of its own, the patches
  are put into its entities, and it is written the way a world is saved. With the whole
  instance the moves are made there, then the entities it removed leave that world, and its
  additions become entities of it: copied under the entity they stand under
  (`World::importEntity` — an instance of another world stays one and is nested from now on; a
  part of the instance moved under an addition is moved, not copied), what they name of the
  instance named by the ids of the placed world. In the world the additions become parts of the
  instance with the ids of parts (`Applied::reidentified`: the editor starts the undo history of
  the world again). A scope that names an addition applies it alone. An addition that is — or
  holds — an instance of a world that holds this one is refused (`Applied::refused`): the world
  would hold itself. **Apply Forced** also takes the written places out of every other instance
  of the world — in the open documents in memory (`worldChanged(…, &applied)`), in the files of
  the project that are not open as text (`Instances::stripApplied`). Apply writes files: it is
  not an undo step. The editor side is one call, `FileDocuments::applyToWorld`: it reads and
  writes the placed file, rewrites the closed files for Apply Forced before the templates are
  read again, lets the open documents follow, and shows the new file in its tab.
- `createFrom` + `convertToInstance` (Save as World: the entities keep their ids in the new
  file, the root keeps its id in the world, the entities under it get derived ids and what
  named them names them still); `unpack` (the mark goes; an instance nested in it becomes an
  instance of its own).

## The editor

- Every `.world` opens in a tab of the center (`WorldFile`), with its own undo history and
  Save; `WorldFile::root` is its root. The Hierarchy starts at the root entity (the top row);
  while the game plays it shows the synthetic top of the running world instead, since what a
  game spawns may stand beside the root.
- A placed world that was saved in its tab, changed on disk or got an Apply reaches its instances
  in the open worlds at once (`AssetHandlerEditor::worldChanged`), and the panels and the gizmo of
  the world in front read them again (`FileDocumentsOutput::documentsDidUpdateInstances`).
- **Any world is played**: a car or a character is tried alone. A world without a main camera
  is framed by the camera of the editor when its tab opens, and its Game view shows it through
  that camera with a note over the frame ("No main camera: the editor camera is shown") for as
  long as the world has none — a script of the game may place one.
- **A part is seen in the game without leaving it**: Play from Start World, in the menu of
  Play, plays the start world of the project in the tab of the part, and Stop brings the part
  back (`context/architecture.md`, "Where Play starts"). A placed world follows its file there
  as everywhere, so the game shows the part as it was saved: Play names in the log the open
  worlds placed in the game whose unsaved edits it does not show
  (`EditorLayer::noteUnsavedPlacedWorlds`).
- **The stage** goes with the camera of the editor: the World view, and the Game view of a world
  without a main camera, show a world that has no main sky under the studio sky of the editor
  (`WorldView::setStageSky`: the default sky, the studio picture) — a part such as a lamp is lit
  while it is edited and while it is played alone. Through a main camera the Game view shows
  the world as the game does: without a sky.
- **The start world is chosen, a part is not taken for it**: a project without a start world
  takes by itself only a world that has a main camera (`FileDocuments::syncStartWorld`). Any
  world is made the start world by hand: "Set as Start World" in the menu of its file in the
  Content Browser, the Start World row of the Export window and of the project settings.
- **The icon of a world file says what the world is**: the start world of the project (the
  globe with the sign of Play), a world with a main camera (the globe), a world without one
  (the sign of an instance: a part of other worlds) — in the Content Browser, on the tab of the
  world and in a field that names it (`EditorHost::assetIcon`; `context/architecture.md`, "The
  icon of a world file"). A world whose camera comes with a world it places — a level with
  the player in it — is a world with a camera.
- In the Hierarchy the entities of an instance are drawn in the accent color, its root with
  the sign of an instance (`Ic::Instance`); an addition keeps the look of a plain entity with a
  `+` over the lower corner of its icon (the topmost entity of the addition).
- The form of an entity of an instance has a strip under the name: the placed world (a click
  opens it), for a part — the instance it is in, how much differs, Revert and Apply (on the
  root — for the whole instance, on a part — for that entity), and a line for what has no row:
  a component or an entity the instance took off (Restore), a part that was moved — under
  another entity of the instance, of the world or of another instance (Put Back: its parent
  and its transform in its world again), an addition (Remove). The strip of an addition says
  what it was added to, with Revert (out of the instance) and Apply (into its world). A row
  whose field differs is marked (`PropertyRow::setOverridden`: the accent color and a bar;
  `"overridden"` as its accessibility value), a section whose component differs by its title.
  Revert, Apply and Apply Forced are in the menu of a section (the component) and in the
  right-click menu of a marked row (the field).
- **A row is found by the field it names** (`PropertyRow::field`, the key of the field in the
  file: every `add…Row` of the form kit takes it). One pass over the rows of a section
  (`EntityEditorView::markSection`) gives both states a row has against other values of its
  field: mixed — the targets differ in it (`ComponentFields` reads the text of the component
  of every target) — and overridden — the instance has it of its own (`Difference::differs`).
  It runs when the form is built and at every step of the history of the world.
- The commands: `world.saveSelection` (Save as World), `world.place` (the worlds selected in
  the Content Browser, into the world on screen), `instance.unpack`, `instance.openWorld`,
  `instance.revert`, `instance.apply`, `instance.applyForced` — the palette, the keymap and the
  `command` tool of the MCP server run them. A world is placed by a drop into the viewport,
  **Add to World** in the Content Browser, or the command; Duplicate, Copy and Paste of an
  instance give instances (the clipboard holds entries).

## Scripts

A field of the type `WorldHandle` names a world: to go to (`WorldAPI::load`) or to place.
`Bamboo::WorldAPI::instantiate(world, …)` places a world in the running one — a new instance
with its own ids, settled like any copy; `instantiate(entity, …)` duplicates an entity of the
world. Both go through the host's `world_Instantiate` of `ScriptHostApi`, which takes the id of
an entity or of a world asset. A world that runs holds the worlds it placed until it stops. An
entity field names an entity of the world only.

## Copies that are not entities (`Panda/Renderer/InstancedModel`)

A system that places a world many times — the particles of an emitter, the trees of a terrain
layer — does not make entities: it takes of the template what it can place cheaply.

- `InstancedModel::ofWorld(world)` is the look of a world: every mesh its entities draw (the
  same list a world makes of its own for a frame, `RenderSystem::MeshList` over the template),
  each with its **place** under the root — the position and the rotation of the root left out
  (a copy stands where the system puts it), its scale kept. The system gives one stream of
  instance matrices per place — where a copy stands × the place — and `InstancedModel::submit`
  draws the meshes of a place with it (`Renderer3D::submitInstanced` of a part: its own
  material → the slot of the imported mesh → the instanced lit one). The stream is a buffer
  the system keeps, or — `offset` — a part of the transient buffer of the frame
  (`Miren::allocTransientVertexBuffer`, no more than `Miren::availTransientVertexBuffer`): what
  stands sparsely and in many kinds is cheaper drawn as one stream of what is in sight than as
  a kept stream per cell (the trees of a terrain, `context/terrain.md`). `ofMesh(mesh,
  material)` is the same thing for one imported mesh: one place, so one stream — the flora
  draws mesh layers and world layers by the same code, and `FloraImposter` bakes the
  billboards of either from the parts.
- `stamp()` is what the model was made of; the serial of the world asset (`Asset::serial()` — a
  number no other loaded asset has, this one read again included) makes the stamp of a world
  change when it is read again, so the systems follow an edit of the world like the instances do.
- The particles (`Modules/Particles`): `world` of the emitter. They take the parts and the
  places of the model, and no stream: a part is drawn by the particle variant of its shader
  (`Renderer3D::submitParticles`), its place in `particlePlace`, each particle computed from the
  records of the emitters (`context/particles.md`) — in the scene pass and the shadow passes.
- The trees (`Modules/Terrain`): `world` of a tree layer. The root stands on the ground (an
  imported mesh stands on the bottom of its box).

**What else of a world works on its copies is a field of the type of a component**
(`ComponentType::copies`, `ComponentCopies`, `Panda/Extensions/ComponentTypes.hpp`): the system
that places copies does not know the kinds, the kinds do not know the system.

- A system asks the registry for the **parts** of a world once (`copyParts(world, root)`): the
  components under the root whose kind takes copies and wants them in that world now — the
  colliders want a running physics — each with where its entity stands under the root (a
  `Pose`: the root at the origin, unturned, the scale kept). It gives a **group** of copies to
  every part (`placeCopies(world, owner, key, parts, copies, count)`: the entity the copies
  belong to, the key the system names the group by, where the root of each copy stands) and
  takes the groups away by their key, or every group of an owner (`clearCopies`,
  `CopyGroup::EVERY_GROUP`). A world without parts costs nothing.
- `kept` — the copies have it as it is: the meshes the system draws (`InstancedModel`), the
  marks (static, the link of an instance). `place` and `clear` — the kind is given the groups:
  the 3D colliders make shapes of one static body per owner, registered for the owner entity (a
  hit names the terrain; `context/physics.md`); an emitter makes every copy a still emission
  that has always gone on, of the emitter as it is when the group is placed, under a seed of
  the place of the copy and with births late by a share of the step of its own — the copies
  do not emit in step (`context/particles.md`). A copy has nothing to start, stop or burst it:
  an emitter that does not play gives its copies nothing.
- Every other kind is not on the copies: scripts, lights, bodies, joints, sounds, cameras. The
  editor names them where a world is given to such a system — under the World row of a tree
  layer, `leftOutOfCopies(root)` as the inspector names the kinds.
- The terrain (`TerrainCopies`) places the trees of a layer in groups of 64 × 64 m. An edit of
  the trees or of the relief under them places the groups of its cells again
  (`TerrainAsset::treeChangesSince` — the regions of the latest changes; one that fell behind
  places all), a change of the layers, of the place of the terrain or of a tree world (its
  stamp) places all of them. A world that runs follows them every frame (its update) and
  places them anew when it starts — now with the colliders; a world that does not run follows
  them in its scene pass, so the emitters of the trees play in the editor.

## The game

The cook reads every world with `Instances::load`, takes the marks off and writes plain
entities to `<path>.pworld`, in binary. A world that is only placed in other worlds is cooked
like a level when anything the cook follows names it (a script field, an emitter, a tree layer
of a terrain); one that only stands in worlds is in them and needs no file of its own. The
runtime's asset handler reads a `.pworld` into the `WorldAsset` when it is first asked for: as
the level the game goes to, or as the template a script, an emitter or a terrain places.

## Checks

The smoke test of the engine (`Panda/Smoke/Main.cpp`, "instances") holds what no scene shows:
the two forms round-trip to the same text, derived ids, patches by path, a missing world kept as
it was, a changed world reaching its instances, Revert, Put Back, Apply, Apply Forced in a file
and in an open world through a nested world, additions — counted, applied whole and one by one,
an added instance nested by Apply, the refusal of an addition that would make a world hold
itself — copies with their own references, the refusal of a world that holds itself, the root
made for a file with several entities at the top (the same at every read). The UI tests hold
two scenarios across the editor: an instance that follows its world except in what is its own,
and an addition that Apply gives to every instance. The colliders of the trees of a world layer
are a smoke check too: a ray stops on the trunk where a tree stands.

## Open items

- The name and the Static toggle of a part are not marked; the strip counts them. The rows of
  the transform keep their own typed mixed state (the rotation is shown as angles, the file
  holds a quaternion).
- A world dropped into the viewport stands where its root says, not under the pointer (a
  dropped model does the same). The Hierarchy takes no drop of a world.
- The Content Browser shows a world by a sign — the start world, a world with a main camera, a
  part — not by a picture of it. The lists that choose a world (the start world, the world of
  an emitter or of a tree layer) show every world alike: their rows are made for the whole
  project at once, and reading every world file to open a list does not scale.
- A placed world follows its file in the game as well: a part with unsaved edits is played from
  the start world as it was saved (the log says so). A game that showed the unsaved part
  would need the same of the editor: a world that follows the open document of a world it
  places, not its file.
- A placed world is read whole with the world that holds it: nesting divides a large location
  among its files and its authors, it does not stream it. Loading the parts of a location by
  distance is the world streaming of `context/architecture.md` ("Open items"), and the instance
  is the unit it would load.
- Save as World, Unpack and an Apply that makes additions parts clear the undo history of the
  document (they change ids). Apply is not undone: the file is written. Apply Forced rewrites
  the closed files at once and leaves the open ones dirty: a document closed without saving
  keeps its overrides.
- A part of an instanced model whose material is blended is drawn with the opaque meshes,
  unsorted. A material on a shader of the project without an instanced variant cannot be drawn
  as instances (the same holds for the mesh layers of the flora).
- A tree with a triangle mesh collider costs a copy of the triangles per tree: a tree wants a
  capsule, a box or a convex mesh.
- The particles of an emitter that are a world are its meshes only: a light or an emitter of
  that world is not on them. Per-copy animation (a butterfly that beats its wings) is not there.
- The warning of a tree layer is made when the page is built: an edit of the tree world shows
  in it when the page is opened again.
