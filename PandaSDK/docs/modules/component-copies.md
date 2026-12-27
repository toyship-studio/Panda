# Copies of a component

Two things a component says about itself when it is copied.

**It names another entity.** Then a copy must name the copy: the wheel of the second car hangs on the
second car.

```cpp
ComponentType type = componentType<TetherComponent>("tetherComponent", encodeTether, decodeTether);
type.entityRefs = [](Entity entity, const EntityRefVisitor &visit) {
    visit(entity.getComponent<TetherComponent>().anchor); // every id of an entity
};
extensions.components.add(type);
```

**It works without an entity.** A terrain places the world of a tree a thousand times and makes no
entities. It draws the meshes; the rest is up to the kinds:

| `type.copies` | |
|---|---|
| `kept = true` | nothing to do: the component means nothing on a copy |
| `place(world, group)` | here are the copies: `group.copies[i] * group.partPose` for each of `group.count` |
| `clear(world, owner, key)` | take the group away; `CopyGroup::EVERY_GROUP` takes all of the owner |
| `wanted(world)` | does it do anything now? Colliders: only while the physics runs |
| nothing set | it does not work on copies, and the editor says so |

`group.owner` is the terrain, `group.part` the entity inside the tree that has the component.
