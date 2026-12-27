# Physics

A **Rigidbody** and a **Collider** make an entity fall, roll and hit. This one jumps off what it touches.

![](../images/physics.jpg)

<div class="langs">

```cpp
void beginCollisionTouch(EntityHandle other) override {
    Rigidbody3DComponentAPI::applyLinearImpulse(getEntity(), Vec3(0, 5, 0));
}
```

```c
static void ballTouched(void *instance, BBEntityHandle other) {
    Ball *self = instance;
    bamboo_rigidbody3d_component_api_apply_linear_impulse(self->entity, (BBVec3){0, 5, 0});
}
```

```swift
override func beginCollisionTouch(_ other: EntityHandle) {
    Rigidbody3DComponentAPI.applyLinearImpulse(entity, impulse: Vec3(x: 0, y: 5, z: 0))
}
```

```rust
fn begin_collision_touch(&mut self, _other: EntityHandle) {
    Rigidbody3DComponentAPI::apply_linear_impulse(self.entity, Vec3::new(0.0, 5.0, 0.0));
}
```

```zig
pub fn beginCollisionTouch(self: *Ball, _: panda.Entity) void {
    c.bamboo_rigidbody3d_component_api_apply_linear_impulse(self.entity, .{ .y = 5 });
}
```

</div>

- **Is Sensor** lets things through and tells the one that enters: a door, a coin, a finish.
- Forces go into `fixedUpdate`, 60 times a second whatever the screen does.
- Doors, ropes, wheels and all the shapes, in 3D and in 2D: [Bodies and joints](../reference/physics.md).
