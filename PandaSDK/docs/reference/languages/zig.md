# Zig

The project is a Zig package: `build.zig` at the root, the sources in `Scripts/<ProjectName>/src`, one
module, `panda`. It is written for **Zig 0.17**.

```zig
const std = @import("std");
const panda = @import("panda");
const c = panda.c;
const MoveScript = @This();

entity: panda.Entity = 0, // the entity the script is on: written by the engine
speed: f32 = 0,
lives: i32 = 0,
travelled: f32 = 0, // what the script keeps for itself

// What the inspector shows and a world keeps.
pub const fields = .{
    .speed = panda.float,
    .lives = panda.integer,
};

pub fn start(self: *MoveScript) void {
    const name = c.bamboo_entity_api_get_name(self.entity);
    defer c.bamboo_string_release(name);
    std.log.info("{s} starts with {d} lives", .{ name.bytes[0..name.length], self.lives });
}

pub fn update(self: *MoveScript, delta_time: f32) void {
    const step: c.BBVec3 = .{ .x = self.speed * delta_time };
    c.bamboo_transform_component_api_translate(self.entity, step);
    self.travelled += step.x;
}
```

- A file that is a structure is a script, its name is the name of the script. So is
  `pub const Coin = struct { … };`.
- It has `entity: panda.Entity = 0`, and every member has a default.
- `pub const order = 5;`: a lower order is called first, 0 is the usual one.
- The engine frees the structure after `shutdown`: release there what the script allocated.
- Every script is named once in `src/root.zig`:

```zig
pub const scripts = .{
    @import("MoveScript.zig"),
    @import("Spawner.zig"),
};
```

| `pub fn` | After `self: *Script` |
|---|---|
| `start`, `shutdown` | nothing |
| `fixedUpdate`, `update`, `lateUpdate` | `time: f32` |
| `beginCollisionTouch`, `endCollisionTouch`<br>`beginSensorOverlap`, `endSensorOverlap` | `other: panda.Entity` |
| `onApplicationFocus`, `onApplicationPause` | `on: bool` |

A function may return an error (`!void`): the log names it, the game goes on.

## Fields

| In `pub const fields` | Member |
|---|---|
| `panda.integer`, `panda.float` | `i32`, `f32` |
| `panda.entity` | `panda.Entity` |
| `panda.texture`, `.material`, `.mesh`, `.world`, `.font` | `c.BBTextureHandle`, … |
| `panda.asset(c.BB_AUDIO_CLIP_HANDLE_ASSET_KIND)` | `c.BBAudioClipHandle`: an asset of a module |
| `panda.list(panda.world)` | `[]const c.BBWorldHandle` |

The items of a list are the engine's: read them, do not free them. A handle is a number and 0 names
nothing.

## The API

The C form of the API, read from its headers as `panda.c`.

| C++ | Zig |
|---|---|
| `WorldAPI::findByTag("Player")` | `panda.call(c.bamboo_world_api_find_by_tag, .{"Player"})` |
| `TransformComponentAPI::setPosition(e, p)` | `c.bamboo_transform_component_api_set_position(e, p)` |
| `Input::isKeyPressed(Key::SPACE)` | `c.bamboo_input_is_key_pressed(c.BB_KEY_SPACE)` |
| `EntityAPI::getScript<Coin>(e)` | `panda.getScript(Coin, e)` |
| `Vec3(1, 2, 3)` | `c.BBVec3{ .x = 1, .y = 2, .z = 3 }` |
| `LOG_INFO("%d", lives)` | `std.log.info("{d}", .{lives})` |
| `std::vector<EntityHandle>` | `c.BBEntityHandleList`: `items`, `count` |

- **Names.** `c.bamboo_<class>_<function>`, `c.BB<Type>`, `c.BB_<ENUM>_<VALUE>`. An overload says what
  more it takes: `c.bamboo_world_api_instantiate_position(original, position)`. There are no defaults:
  the comment in the header names them.
- **`panda.call`** is for a function that takes a text or a list: one value in the place of a pointer
  and a count. Any other function is called as it is.
- **Text and lists out** are yours:

```zig
const name = c.bamboo_entity_api_get_name(entity);
defer c.bamboo_string_release(name);
const text: []const u8 = name.bytes[0..name.length];
```

```zig
const found = panda.call(c.bamboo_world_api_find_all_by_tag, .{"Enemy"});
defer c.bamboo_list_release(found.items);
for (found.items[0..found.count]) |enemy| c.bamboo_world_api_destroy_entity(enemy);
```

- **A pointer parameter** is a place the function writes to: `c.bamboo_input_try_get_touch(0, &touch)`.
- **Another script** is a `?*Coin`: `if (panda.getScript(Coin, e)) |coin| coin.take();`. It ends with
  its entity: do not keep the pointer.
- **A refused call** does nothing and returns zero; the log says what was refused. To ask in the code:
  `c.bamboo_error_take(null) != c.BB_ERROR_NONE`.
- **A panic** stops the program, the editor too while the game plays in it.
- **Threads.** Everything runs on the thread of the scripts. `c.bamboo_async_run(desc, work, complete)`
  runs `work` on another one: it may call `c.bamboo_math_…`, the log and the context of its job. Free
  the shared context in the `release` of `complete`.

## Interface

`c.PU<Type>`, `c.pandaui_<class>_<function>`. What the views are: [Interface](../interface.md).

```zig
const panda = @import("panda");
const c = panda.c;
const Menu = @This();

entity: panda.Entity = 0,
first_level: c.BBWorldHandle = 0,

pub const fields = .{ .first_level = panda.world };

fn play(context: ?*anyopaque, _: ?*c.PUButton) callconv(.c) void {
    const self: *Menu = @ptrCast(@alignCast(context));
    c.bamboo_world_api_load(self.first_level);
}

fn show(view: ?*c.PUView) void {
    const window = c.pandaui_window_main();
    defer c.pandaui_window_release(window);
    c.pandaui_window_set_root_view(window, view);
}

pub fn start(self: *Menu) void {
    // Released when `start` returns: the window holds the column by then, and the column
    // what is in it.
    const title = panda.call(c.pandaui_label_create_with_text, .{"Hello"});
    defer c.pandaui_view_release(panda.as(c.PUView, title));
    c.pandaui_label_set_font(title, c.pandaui_font_bold_system_font(28));
    c.pandaui_label_set_text_alignment(title, c.PU_TEXT_ALIGNMENT_CENTER);
    const button = panda.call(c.pandaui_button_create_with_title, .{"Play"});
    defer c.pandaui_view_release(panda.as(c.PUView, button));
    c.pandaui_button_set_on_click(button, .{ .context = self, .invoke = play });

    const column = c.pandaui_stack_view_vertical(12);
    defer c.pandaui_view_release(panda.as(c.PUView, column));
    c.pandaui_layout_set_padding(panda.as(c.PUView, column), 24);
    c.pandaui_stack_view_add_arranged_subview(column, panda.as(c.PUView, title));
    c.pandaui_stack_view_add_arranged_subview(column, panda.as(c.PUView, button));
    show(panda.as(c.PUView, column));
}

pub fn shutdown(_: *Menu) void {
    show(null);
}
```

- What a function returns is yours: release it once. What you pass is lent. A view lives while
  something holds it.
- To a base class, or down to another one (null when it is not one): `panda.as(c.PULabel, view)`.
- A callback is `callconv(.c)` with a `context`, and a `release` for a context allocated for it.
- A list of views: release each view, then `c.pandaui_list_release(@ptrCast(views.items))`.
- `c.pandaui_animate(animation, changes, completion)` animates what `changes` sets.

## A view of your own

A `View` with a table of your methods. A method gets `self`, then the view; an entry you leave out is
the one of `View`.

```zig
const std = @import("std");
const panda = @import("panda");
const c = panda.c;

/// A meter: a bar that a press sets. What the view keeps is the `self` its methods are given.
const Meter = struct {
    value: f32 = 0.5, // from 0 to 1

    const methods: c.PUViewMethods = .{
        .intrinsic_content_size = size,
        .pointer_down = down,
        .draw = draw,
    };

    fn create() ?*c.PUView {
        const meter = std.heap.c_allocator.create(Meter) catch return null;
        meter.* = .{};
        // The view owns the meter from here on: `release` is called with it when the view goes.
        return c.pandaui_view_create_with_methods(&methods, meter, release);
    }

    fn release(self: ?*anyopaque) callconv(.c) void {
        std.heap.c_allocator.destroy(of(self));
    }

    fn of(self: ?*anyopaque) *Meter {
        return @ptrCast(@alignCast(self));
    }

    fn size(_: ?*anyopaque, _: ?*c.PUView) callconv(.c) c.PUSize {
        return .{ .width = 160, .height = 12 };
    }

    fn draw(self: ?*anyopaque, view: ?*c.PUView, bounds: c.PURect) callconv(.c) void {
        const context = c.pandaui_view_get_context(view);
        const radii = c.pandaui_corner_radii_create(bounds.size.height / 2);
        const track: c.PUColor = .{ .r = 1, .g = 1, .b = 1, .a = 0.15 };
        const fill: c.PUColor = .{ .r = 0.25, .g = 0.62, .b = 0.98, .a = 1 };
        c.pandaui_ui_renderer_draw_rounded_rect(context, bounds, radii, track);
        var bar = bounds;
        bar.size.width *= of(self).value;
        c.pandaui_ui_renderer_draw_rounded_rect(context, bar, radii, fill);
    }

    fn down(self: ?*anyopaque, view: ?*c.PUView, event: [*c]c.PUPointerEvent) callconv(.c) bool {
        const place = c.pandaui_pointer_event_location_in_view(event.*, view);
        const width = c.pandaui_view_get_bounds(view).size.width;
        of(self).value = std.math.clamp(place.x / width, 0, 1);
        c.pandaui_view_set_needs_display(view);
        return true;
    }
};
```

- The view owns `self` and calls the last argument when it goes.
- `c.pandaui_view_base_<method>(view, …)` is the method of the class, for the rest of the work.
- A button of your own: `c.pandaui_view_begin_with_methods(&methods, self, release);`, then make the
  button as usual. Its states are in the table too (`set_highlighted`).

## Building

| File | |
|---|---|
| `build.zig` | the build of the scripts: add packages here |
| `Scripts/<ProjectName>/src/root.zig` | the list of the scripts |

- Zig 0.17 ([ziglang.org](https://ziglang.org/download/)) builds for every platform from any machine.
  The Windows build has not been run on a Windows machine yet.
- After the first build `zig build check` compiles the scripts, and zls shows the errors when a file is
  saved.
- A package: `zig fetch --save <url>`, then in `build.zig`

```zig
const game = sdk.addScripts(b);
game.addImport("zmath", b.dependency("zmath", .{}).module("root"));
```

- A library of the system is not named by `linkSystemLibrary` but in
  `Scripts/<ProjectName>/CMakeLists.txt`: [Libraries](../build.md#libraries).
