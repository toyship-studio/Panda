# Load, place, remove

A menu is a world, a level is a world, a coin is a world too.

<div class="langs">

```cpp
WorldAPI::load(level);                      // leave this world for another one
WorldAPI::instantiate(coin, Vec3(0, 3, 0)); // place one more world in this one
WorldAPI::destroyEntity(getEntity());       // take an entity away, with all under it
```

```c
bamboo_world_api_load(self->level); // leave this world for another one
// place one more world in this one
bamboo_world_api_instantiate_world_position(self->coin, (BBVec3){0, 3, 0});
bamboo_world_api_destroy_entity(self->entity); // take an entity away, with all under it
```

```swift
WorldAPI.load(level)                                     // leave this world for another one
WorldAPI.instantiate(coin, position: Vec3(x: 0, y: 3, z: 0)) // place one more world in this one
WorldAPI.destroyEntity(entity)                           // take an entity away, with all under it
```

```rust
WorldAPI::load(self.level); // leave this world for another one
// place one more world in this one
WorldAPI::instantiate_world_position(self.coin, Vec3::new(0.0, 3.0, 0.0));
WorldAPI::destroy_entity(self.entity); // take an entity away, with all under it
```

```zig
c.bamboo_world_api_load(self.level); // leave this world for another one
// place one more world in this one
_ = c.bamboo_world_api_instantiate_world_position(self.coin, .{ .y = 3 });
c.bamboo_world_api_destroy_entity(self.entity); // take an entity away, with all under it
```

</div>

`level` and `coin` are [fields](../reference/fields.md) that hold a world: the inspector says which one.

A new world comes at the end of the frame. A placed one is there at once, its scripts started.
