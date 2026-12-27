# Sound

Put a sound into `Assets/`, an **Audio Source** on an entity and an **Audio Listener** on the camera.

<div class="langs">

```cpp
AudioSourceComponentAPI::playOneShot(getEntity()); // a step, a shot: they may overlap
AudioSourceComponentAPI::play(getEntity());        // music, an engine: one voice
```

```c
bamboo_audio_source_component_api_play_one_shot(self->entity, 1, 1); // a step, a shot: they may overlap
bamboo_audio_source_component_api_play(self->entity);                // music, an engine: one voice
```

```swift
AudioSourceComponentAPI.playOneShot(entity) // a step, a shot: they may overlap
AudioSourceComponentAPI.play(entity)        // music, an engine: one voice
```

```rust
AudioSourceComponentAPI::play_one_shot(self.entity, 1.0, 1.0); // a step, a shot: they may overlap
AudioSourceComponentAPI::play(self.entity);                    // music, an engine: one voice
```

```zig
_ = c.bamboo_audio_source_component_api_play_one_shot(self.entity, 1, 1); // a step, a shot: they may overlap
_ = c.bamboo_audio_source_component_api_play(self.entity);                // music, an engine: one voice
```

</div>

- **Spatial** makes it come from its place: near and loud, far and quiet.
- **Bus** puts it with the music, the effects or the interface. `AudioAPI` sets the volume of each: that
  is the page of settings of your game.
- To cross two pieces of music, take two sources and move their volumes.
