# Physics

`Modules/Physics`: 3D on box3d behind `Physics3D`, 2D on box2d behind `Physics2D`, with the same life.
The core knows no physics; a world without the module answers every call with nothing. For users:
`PandaSDK/docs/guide/physics.md`, `PandaSDK/docs/reference/physics.md`.

- Two world systems: `physics` (the life of the bodies, the poses) and `physics.step`. The scripts stand
  between them, so `fixedUpdate` runs after a step is opened and before it is taken.
- Another module puts its bodies in through `World::findContext<Physics3D>()` from a system that runs after
  `physics`. The terrain does, and is off when physics is off.
- Scripts reach it by the table `physics`; its version must match exactly.

## The step

- **The step is fixed**: 1/60 s, four substeps. `World::update` spends the time of a frame in whole steps.
- **A frame is worth at most four steps.** The capped time goes to the scripts too, so on a slow frame the
  whole game slows down together, and no timer runs ahead of the physics.
- A body is drawn between its last two poses, one step behind: it moves smoothly at any frame rate.
  Queries answer for the pose of now. So the pose depends on the phase, as in Unity.
- **A transform set from outside is a teleport.** The velocity is zeroed and the way there is not drawn.
  `moveCharacter` is a motion: call it from `fixedUpdate`.
- A force acts over the next step, an impulse at once.

## Bodies

- **A collider without a body of its own joins the body above it** (a compound body): a table is one body.
  A ray hits the part; mass, impulses and velocities asked of a part are those of the whole.
- **The hierarchy does not hold bodies together, joints do.** A parent the solver moves does not carry the
  bodies under it. A parent moved from outside does: every body of its subtree is teleported.
- `EntityBodies` is the only door to the table of bodies. The world counts tracked entities by subtree
  (`World::trackEntity`), so a transform with no bodies under it costs one lookup.
- An edit of a property makes the body again, at rest. An added or removed collider makes it again with its
  motion. Either way its joints are made again, from the pose of that moment.
- The triangles of a mesh collider are for static bodies. A moving one needs `convex`; otherwise it has no
  shape and a warning, and nothing is put in its place.
- Copies of a world without entities get shapes on one static body per owner: `instances.md`, "Copies that
  are not entities".
- box3d caps the spin at a quarter of a turn per step, about 47 rad/s. The cap is lifted for a body that
  carries a wheel joint, and only when it is created.

## Joints

- A joint stands on one entity and names the other; both have bodies of their own. It keeps the pose they
  have when it is made: limits are measured from there.
- It lives while its component does: a script breaks a weld by removing the component, once
  `Joint3DAPI::getReaction` says too much.
- box3d does not hold many bodies together rigidly by welds. A cabinet is a compound body.
- **A wheel joint stands on the wheel** and names the chassis. Frames of box3d: X is the suspension, Z the
  spin. The stiffness of the suspension is taken over the reduced mass of the two bodies, not the mass of
  the car, so a car needs a much higher frequency than its ride has.
- The setters of box3d wake nobody: `Physics3D` wakes the bodies when a target changes and while a motor
  drives. A brake set every frame does not keep a parked car awake.

What two kinds of cars taught:

- On wheels with joints the grip is the friction of the contact, the same in every direction.
- On rays, what depends on a place is a force and what depends on a velocity is an impulse sized by
  `getMassData`. Forces from velocities overshot at 60 frames and diverged at 30. A ray sees nothing beside
  it.

## In the editor

A joint is drawn as authored, with a line to the nearest point of the other body: its origin may lie far
from where it is seen. The outlines are an overlay of the viewport, switched in the editor settings.

## Open items

- The step on workers: box3d can, the API of scripts is for the main thread.
- A call to move a kinematic body to a place, so that the solver carries it.
- Fields for the center of mass and the damping; a cylinder; friction above 1 in the inspector.
- Events of a joint in place of asking for its reaction; the parallel joint; a motor of a hinge from
  scripts.
- `TransformComponentAPI` is in the space of the parent, the physics in that of the world: a script on a
  child cannot ask where it is.
- The triangles of a mesh collider cooked at export: now they are built at the start of a world.

Rejected for a moved parent: marking it and telling the physics before the step (a `setPosition` followed
by a velocity would lose the velocity); caching world matrices (it does not find the bodies); bodies
outside the hierarchy (a parent would no longer move them).
