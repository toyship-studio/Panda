# Particles

A **Particle Emitter** throws sparks, smoke, leaves. Its fields are in the inspector, and the world shows
them at once.

![](../images/particles.jpg)

<div class="langs">

```cpp
ParticleEmitterComponentAPI::emit(getEntity(), 40); // a burst
```

```c
bamboo_particle_emitter_component_api_emit(self->entity, 40); // a burst
```

```swift
ParticleEmitterComponentAPI.emit(entity, count: 40) // a burst
```

```rust
ParticleEmitterComponentAPI::emit(self.entity, 40); // a burst
```

```zig
_ = c.bamboo_particle_emitter_component_api_emit(self.entity, 40); // a burst
```

</div>

- With **Rate** 0 it waits for a script.
- With **World** set, every particle is a whole world: a leaf, a coin.
- With a [shader of yours](../reference/particle-shaders.md) they fly your way.
