# Scripts

The engine calls the functions of a script. Every one of them is optional.

| Function | When |
|---|---|
| `start()` | once, before the first frame of the script |
| `fixedUpdate(step)` | before each physics step, 60 a second: forces, motors, a character |
| `update(deltaTime)` | every frame: the game |
| `lateUpdate(deltaTime)` | every frame, after every `update`: cameras |
| `beginCollisionTouch(other)`<br>`endCollisionTouch(other)` | two bodies touch, part |
| `beginSensorOverlap(sensor)`<br>`endSensorOverlap(sensor)` | this entity enters, leaves a sensor. The sensor itself is not told |
| `onApplicationFocus(focused)` | the game gets, loses the input |
| `onApplicationPause(paused)` | the game is suspended, goes on |
| `shutdown()` | once, at the end |

Save in `onApplicationPause(true)`: a phone ends a suspended game without calling `shutdown`.

## Time

- `deltaTime` is never more than 1/15 s. On a slower frame the whole game slows down together.
- `ApplicationAPI::getTime()` is the real time.
- Bodies are moved in `fixedUpdate`. In `update` a body stands between two steps, so it looks smooth.

## Input

- `isKeyPressed` is a state, `isKeyJustPressed` is true once: for one frame in `update`, for one
  step in `fixedUpdate`.
- `ApplicationAPI::setCursorLocked(true)` gives the mouse to the game alone. A lost focus frees it:
  lock it again in `onApplicationFocus(true)`.
- In the editor the game has the input while the Game is on screen and has the keyboard.
- `Haptics::play(Haptic::Light)` taps the hand on a phone and does nothing elsewhere.

## World

| Call | |
|---|---|
| `WorldAPI::load(world)` | another world, at the end of the frame |
| `WorldAPI::instantiate(world, …)` | places a world in the running one |
| `WorldAPI::instantiate(entity, …)` | a copy of an entity with everything under it |
| `WorldAPI::destroyEntity(entity)` | gone after the functions that run now |
| `WorldAPI::findByTag(tag)` | the entity with a tag |
| `SkyComponentAPI::setMain(entity)` | another sky; the camera and the sun have the same call |

- A copy takes a parent, a position and a rotation, and is whole when the call returns: its bodies
  are in the simulation, its scripts have started.
- Setting a transform is a teleport, with the bodies of the entities under it.
  `CharacterMoverAPI::move` is a motion.

## Another script

`EntityAPI::getScript<Coin>(entity)` is the script of that class on an entity, or nothing.

```cpp
void Player::beginSensorOverlap(EntityHandle sensor) {
    if (auto coin = EntityAPI::getScript<Coin>(sensor)) { coin->take(); }
}
```

- The class may be one the script is derived from: a base class, an interface several scripts have.
- A script ends with its entity. Ask again rather than keep what you got.
