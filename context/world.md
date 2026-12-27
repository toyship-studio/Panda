# World

`World` (`Panda/include/Panda/GameLogic/World.hpp`) owns the entities, the state of its systems and
its undo history. The work of a frame is done by the systems (`GameLogic/Systems` and the modules).
`World` and `Entity` contain no `#ifdef PND_EDITOR`.

## Worlds of a process

- **A world is an object.** Many are alive at once: the edited one, the playing copy, the scratch
  world of a paste, the stage of a preview. A function works on the world it was given; nothing asks
  for "the current world".
- **One world runs at a time** (`startRunning` … `finishRunning`): `GameContext::getRunningWorld()`.
  The scripts and the script hosts of the modules address it, so a script never names a world. Only it
  talks to the script bundle: other worlds hold entities with the same ids.
- **A world does not draw itself, a `WorldView` does**: the targets, the passes, the light fitted to a
  camera, whatever is kept between frames. Any world is drawn through a view, and several views draw
  in one frame. The game has one; the editor has one for its viewports and one for each kind of
  preview.

## The frame

1. **`World::update` is the simulation**, for a world that runs. It takes the systems through the
   phases (`FramePhase`): `PreFixed`; `Fixed`, once per step of the physics; `PostPhysics`, the
   poses of the bodies for the frame; `Update`, the modules and then the scripts; `PostUpdate`, the
   `lateUpdate` of the scripts.
2. **`WorldView::render` is the picture.** The camera is asked after the simulation, because scripts
   move it. The view reads the meshes once, fits the light and makes the passes: the shadows, then the
   scene. The world is walked for the scene first and for the depth passes after it: that walk is
   where a system that follows the camera moves its state (the levels of a terrain).
3. **`WorldView::develop` is the look**: fog, exposure, bloom, the chain of the camera, the tonemap —
   into a texture of the view, or by `developInto` into the screen.

- A pass only sets the order (`WorldView::submitWorld`): the sky, the sprites, the systems of the
  modules (`WorldSystem::submit`), the meshes. The core knows nothing of a terrain.
- `submit` gets no delta time and `update` runs only in play: a system that changes with time reads a
  clock.
- The loop (`Application::loop`) sleeps until a frame is due. An application nobody looks at rests
  (`setRestInterval`) until an event of a window: the editor behind another one makes ten frames a
  second (`EditorLayer::updatePace`).

## The main one of a kind

A world has no settings. It uses one camera, sun, sky, wind and season: of each kind the component
with `isMain` (`World::findMain`). The others are spares until `World::setMain`.

- What joins a world never takes the place of what it uses: a component added next to a main one, a
  duplicate, a paste, a placed world come as spares. Two main ones are a mistake only a file can hold,
  and the reader names them in a warning.
- Without a main sky there is no ambient, no light of a sky and no fog; without a sun no sunlight and
  no cascades; without a wind it is calm; without a season it is summer; without a camera the game
  shows nothing.
- A new kind is registered with `mainComponentType<T>`.

## Copies

- Play copies a world whole: every pool of the registry, without knowing the types.
- A copy of entities is one operation with three faces: `duplicateEntity`, `importEntity` (from another
  world: a paste) and `instantiate` (from a world asset, `instances.md`). A reference between two copied
  entities follows the copies, one to an outsider stays: a component says which of its fields name
  entities (`ComponentType::entityRefs`).
- An entity never gets the id of an asset (`World::newEntityId`): a script call takes either.
- A system may place a world many times without entities (the trees of a terrain): `instances.md`,
  "Copies that are not entities".

## Changing a world

- **The hierarchy has one entry, `World::setParent`.** Both sides of the link, the transform, the
  bodies, the counters and the flags are kept together there; the links are private to `World`.
- **Destruction has one entry, `World::destroy`.** A world that does not run destroys at once. A
  running one does it between the passes of the frame, so a walk over the scripts or the contacts
  never meets a dead entity; an accepted request is never dropped.
- An entity deleted in the editor stays as a tombstone (`DeletedComponent`), invisible to the world,
  until its command leaves the history. The runtime never makes one.
- The change flag, the structure version and the history of commands belong to each world. Edits made
  in play go away with the playing copy: nothing flows back from it.

## The file

- `WorldMapper` writes an entity as keys named after its component types. A key without a type — a
  module that is not loaded — is kept and written back. The mapper stays instead of a reflection of the
  components: what it converts on the way is meant.
- The order of siblings is derived, not stored: those with children first, then by name, then by id
  (`World::orderedChildren`). A world saved twice is the same text.
- A load repairs a broken hierarchy and warns: the field `parent` is the truth.
- A component has a text form too (`saveComponent`, `loadComponent`): the clipboard of the inspector.

## Open items

- An open world that is not active keeps what its systems built for drawing until its tab closes: the
  systems have no hook for it.
