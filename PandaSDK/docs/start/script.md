# A script

A script says what its entity does. This one turns it.

<div class="langs">

```cpp
// Scripts/MyGame/src/Spinner.cpp
#include <Bamboo/Bamboo.hpp>
#include <Bamboo/Components/TransformComponentAPI.hpp>
#include <Bamboo/Script.hpp>

class Spinner : public Bamboo::Script {
public:
    float speed;

    PANDA_FIELDS_BEGIN(Spinner)
    PANDA_FIELD(speed)
    PANDA_FIELDS_END

    void update(float deltaTime) override {
        Bamboo::TransformComponentAPI::rotateEuler(getEntity(), {0, speed * deltaTime, 0});
    }
};
REGISTER_SCRIPT(Spinner)
```

```c
// Scripts/MyGame/src/Spinner.c
#include <PandaScript.h>

typedef struct Spinner {
    BBEntityHandle entity;
    float speed;
} Spinner;

static void spinnerUpdate(void *instance, float deltaTime) {
    Spinner *self = instance;
    BBVec3 turn = {0, self->speed * deltaTime, 0};
    bamboo_transform_component_api_rotate_euler(self->entity, turn);
}

PANDA_SCRIPT(Spinner) {
    PANDA_FIELD(speed, FLOAT);
    script->methods.update = spinnerUpdate;
}
```

```swift
// Scripts/MyGame/src/Spinner.swift
import Bamboo

final class Spinner: Script {
    @Field var speed: Float = 0

    override func update(_ deltaTime: Float) {
        TransformComponentAPI.rotateEuler(entity, degrees: Vec3(x: 0, y: speed * deltaTime, z: 0))
    }
}
```

```rust
// Scripts/MyGame/src/spinner.rs
// In lib.rs: `mod spinner;`, and `spinner::Spinner` in the list of scripts.
use bamboo::*;

#[derive(Default)]
pub struct Spinner {
    entity: EntityHandle,
    speed: f32,
}

script!(Spinner { speed });

impl Script for Spinner {
    fn update(&mut self, delta_time: f32) {
        TransformComponentAPI::rotate_euler(self.entity, Vec3::new(0.0, self.speed * delta_time, 0.0));
    }
}
```

```zig
// Scripts/MyGame/src/Spinner.zig
// In root.zig: `@import("Spinner.zig")` in the list of scripts.
const panda = @import("panda");
const Spinner = @This();

entity: panda.Entity = 0,
speed: f32 = 0,

pub const fields = .{ .speed = panda.float };

pub fn update(self: *Spinner, delta_time: f32) void {
    panda.c.bamboo_transform_component_api_rotate_euler(self.entity, .{ .y = self.speed * delta_time });
}
```

</div>

1. Save the file and press <kbd>⌘B</kbd>: the editor builds it.
2. **Add Component → Spinner** puts it on the selected entity. `speed` is a field: give it 90.
3. Press **Play**.

<img src="../images/script.png" width="338" alt="The script in the inspector: its field, Speed, is 90">

Next to know: [when each function is called](../reference/scripts.md), [what a field may be](../reference/fields.md),
[the whole API](../reference/api.md).
