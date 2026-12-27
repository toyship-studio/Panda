# Keys and touches

Ask in `update` what the player does.

<div class="langs">

```cpp
if (Input::isKeyPressed(Key::D)) { walk(deltaTime); } // as long as it is down
if (Input::isKeyJustPressed(Key::SPACE)) { jump(); }  // once

for (int i = 0; i < Input::touchCount(); ++i) {
    press(Input::getTouch(i)); // id, x, y: a finger, in points
}
```

```c
if (bamboo_input_is_key_pressed(BB_KEY_D)) { walk(self, deltaTime); } // as long as it is down
if (bamboo_input_is_key_just_pressed(BB_KEY_SPACE)) { jump(self); }   // once

for (int i = 0; i < bamboo_input_touch_count(); ++i) {
    press(self, bamboo_input_get_touch(i)); // id, x, y: a finger, in points
}
```

```swift
if Input.isKeyPressed(.d) { walk(deltaTime) } // as long as it is down
if Input.isKeyJustPressed(.space) { jump() }  // once

for index in 0..<Input.touchCount() {
    press(Input.getTouch(index)) // id, x, y: a finger, in points
}
```

```rust
if Input::is_key_pressed(Key::D) { self.walk(delta_time); } // as long as it is down
if Input::is_key_just_pressed(Key::Space) { self.jump(); }  // once

for index in 0..Input::touch_count() {
    self.press(Input::get_touch(index)); // id, x, y: a finger, in points
}
```

```zig
if (c.bamboo_input_is_key_pressed(c.BB_KEY_D)) self.walk(delta_time); // as long as it is down
if (c.bamboo_input_is_key_just_pressed(c.BB_KEY_SPACE)) self.jump();  // once

for (0..@intCast(c.bamboo_input_touch_count())) |index| {
    self.press(c.bamboo_input_get_touch(@intCast(index))); // id, x, y: a finger, in points
}
```

</div>

The mouse is there too: buttons, place, motion and wheel. A button of an [interface](../start/interface.md) needs
none of this: it hears a finger and a mouse by itself.
