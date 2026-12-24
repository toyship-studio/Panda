# Scripts in Zig

A project whose `"language"` is `zig` (`.Panda/project.json`) is written in Zig: its scripts, the
screens of the game and every other source of it. What a script and a field are, when each
method is called and what the inspector does with a field is said in [Scripting](scripting.md),
and holds here word for word; this page is how it is written in Zig.

The project is a Zig package — `build.zig` at its root, the sources in
`Scripts/<ProjectName>/src` — built by zig with the module `panda` of the PandaSDK. Zig reads the
C headers of the SDK itself: the game API and the interface are the C form of them
(`CBamboo/CBamboo.h`, `CPandaUI/CPandaUI.h`), as `panda.c`.

Zig changes between its versions, and the PandaSDK is written for one of them: **Zig 0.17**.

## A script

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

The scripts of a project are listed in `src/root.zig`:

```zig
pub const scripts = .{
    @import("MoveScript.zig"),
    @import("Spawner.zig"),
};
```

- A structure that `scripts` lists is a script, and its name is the `name` of the script in a
  world: the name of the file for a file that is a structure (`MoveScript.zig`), the name of the
  declaration for `pub const Coin = struct { … };`. A new script is a file added to the list;
  two scripts of one name do not compile.
- A script has `entity: panda.Entity = 0`, the entity it is on, and every member has a default
  value. The engine makes the structure with the defaults for an entity that has the script,
  writes `entity` and the fields, and frees it after `shutdown`. What a script allocates it
  releases in its `shutdown`.
- The methods are the `pub fn`s of these names, each with the structure as its first parameter;
  all are optional:

  | Method | Its parameters after `self: *Script` |
  | --- | --- |
  | `start`, `shutdown` | none |
  | `fixedUpdate` | `step_time: f32` |
  | `update`, `lateUpdate` | `delta_time: f32` |
  | `beginCollisionTouch`, `endCollisionTouch` | `other: panda.Entity` |
  | `beginSensorOverlap`, `endSensorOverlap` | `sensor: panda.Entity` |
  | `onApplicationFocus` | `focused: bool` |
  | `onApplicationPause` | `paused: bool` |

  A method with other parameters does not compile. One that is not `pub` is the script's own:
  the engine does not see it, and neither does it see `fields` without `pub`. A method may
  return an error (`!void`): the log names it, and the game goes on.
- The scripts of a lower order are called first: `pub const order = 5;`. The order is 0 unless
  a script says otherwise.

## Fields

`pub const fields` publishes members of the structure: each appears in the inspector and gets
its value from the world.

| Kind | The member |
| --- | --- |
| `panda.integer` | `i32` |
| `panda.float` | `f32` |
| `panda.entity` | `panda.Entity`, an entity of the world |
| `panda.texture`, `panda.material`, `panda.mesh`, `panda.world`, `panda.font` | the handle of the asset: `c.BBTextureHandle`, `c.BBMaterialHandle`, `c.BBMeshHandle`, `c.BBWorldHandle`, `c.BBFontHandle` |
| `panda.asset("kind")` | the handle of an asset of a kind a module brings: `c.BBAudioClipHandle` |
| `panda.list(kind)` | a slice of the above: `[]const T` |

```zig
const panda = @import("panda");
const c = panda.c;
const Spawner = @This();

entity: panda.Entity = 0,
period: f32 = 0,
target: panda.Entity = 0,
enemy: c.BBWorldHandle = 0,
clip: c.BBAudioClipHandle = 0,
levels: []const c.BBWorldHandle = &.{},
delays: []const f32 = &.{},

pub const fields = .{
    .period = panda.float,
    .target = panda.entity,
    .enemy = panda.world,
    .clip = panda.asset(c.BB_AUDIO_CLIP_HANDLE_ASSET_KIND), // an asset of a kind a module brings
    .levels = panda.list(panda.world), // a list of any of them
    .delays = panda.list(panda.float),
};
```

- The fields stand in the inspector in the order `fields` names them.
- The items of a list are the engine's: a script reads them — `for (self.levels) |level| …` —
  and does not free or replace them.
- The inspector shows `period` as Period and `first_level` as First Level. The world is the only
  source of the value: the engine writes every field before `start`, and a field the world does
  not list is zero — the default a member is given here holds only until then.
- A member of another type than its kind holds does not compile. The handles are all numbers of
  32 bits, though: the compiler does not tell a texture from an entity, the kind of the field
  does.
- A handle of an asset comes from a field and from nowhere else. 0 names nothing.

## The API

The API is the C++ API of [Scripting](scripting.md) and of the headers, in the form of C, as
Zig reads it — `panda.c`:

| C++ | Zig |
| --- | --- |
| `WorldAPI::findByTag("Player")` | `panda.call(c.bamboo_world_api_find_by_tag, .{"Player"})` |
| `TransformComponentAPI::setPosition(entity, position)` | `c.bamboo_transform_component_api_set_position(entity, position)` |
| `Input::isKeyPressed(Key::SPACE)` | `c.bamboo_input_is_key_pressed(c.BB_KEY_SPACE)` |
| `Vec3(1, 2, 3)` | `c.BBVec3{ .x = 1, .y = 2, .z = 3 }` |
| `LOG_INFO("lives: %d", lives)` | `std.log.info("lives: {d}", .{lives})` |
| `std::vector<EntityHandle>` | `c.BBEntityHandleList`: `items` and `count` |

- A function is `c.bamboo_<class>_<function>` in snake case, a type `c.BB<Name>`, a value of an
  enumeration `c.BB_<ENUM>_<VALUE>`. Of the functions C++ overloads the first has the plain name
  and the others say what they take that it does not: `c.bamboo_world_api_instantiate(original)`,
  `c.bamboo_world_api_instantiate_position(original, position)`,
  `c.bamboo_world_api_instantiate_world_position(world, position)`. Every argument is written,
  and where C++ has a default the comment of the function names it
  (`// The defaults: fade_seconds 0.02.`). The headers are the list —
  `include/CBamboo/CBamboo.h` and `include/CPandaUI/CPandaUI.h` of the PandaSDK — and their
  comments are those of the C++ API.
- A text goes in as its bytes and their count, and a list as its items and their count: two
  parameters of the header each. `panda.call` gives both from one value — a string literal, a
  slice, a pointer to an array:

  ```zig
  const player = panda.call(c.bamboo_world_api_find_by_tag, .{"Player"});
  panda.call(c.pandaui_label_set_text, .{ label, text });
  const fits = panda.call(c.bamboo_terrain_api_set_heights, .{ terrain, 0, 0, 2, 2, &heights });
  ```

  Everything else is written as the function takes it, and a structure may be written in
  place: `.{ .x = 1 }` for a point, `.{ .context = self, .invoke = clicked }` for a callback. A
  function that takes no text and no list is called as it is, and so may any other be, with
  the two written out (`tag.ptr, tag.len`).
- A string comes out as a `c.BBString` the caller releases:

  ```zig
  const name = c.bamboo_entity_api_get_name(entity);
  defer c.bamboo_string_release(name);
  const text: []const u8 = name.bytes[0..name.length];
  ```

- A list comes out as its items and their count, and the caller releases the items:

  ```zig
  const found = panda.call(c.bamboo_world_api_find_all_by_tag, .{"Enemy"});
  defer c.bamboo_list_release(found.items);
  for (found.items[0..found.count]) |enemy| c.bamboo_world_api_destroy_entity(enemy);
  ```

- A parameter that is a pointer is a place of the caller the function writes to:
  `var touch: c.BBInputTouch = .{}; if (c.bamboo_input_try_get_touch(0, &touch)) …`.
- `std.log` writes the log — the Output panel of the editor, the console of a game:
  `std.log.info`, `std.log.warn`, `std.log.err`; a scoped log (`std.log.scoped(.player)`) puts
  its scope before the line.
- A job of `Async` works on a worker thread and completes on the thread of the scripts:
  `c.bamboo_async_run(desc, work, complete)` takes a function for each. The work computes: of
  the engine it calls only what the header says may be called on any thread — the context of
  its job, `c.bamboo_math_…`, the log. What the two functions share is their `context`, and
  the `release` of `complete` frees it: called once, when the job is over — after the
  completion, or without it for a job that was taken back.
- The modules of the project add their own API the same way
  (`c.bamboo_character_mover_api_…`, `c.bamboo_audio_source_component_api_…`).

A call the engine refuses does nothing and returns zero — no entity, an empty string — and the
game goes on. The log says what was refused, once for the method it happened in:
`MoveScript.update: …`. A script that has to know asks itself, right after the call:
`c.bamboo_error_take(null) != c.BB_ERROR_NONE`.

A panic — a failed `unreachable`, an index out of range, an overflow in a build with the safety
checks — stops the program: the editor, while the game plays in it. The scripts are built with
the checks for the editor (`Debug`) and without them for a Release export (`ReleaseFast`).

Everything else of the API, a script and the interface is called on one thread, the one that
calls the methods of the scripts.

## The interface

The interface of a game is views of PandaUI ([The UI of a game](ui.md)), through the same
`panda.c`: types `c.PU<Name>`, functions `c.pandaui_<class>_<function>`; what is
`view.alpha = 0.5` in UIKit is `c.pandaui_view_set_alpha(view, 0.5)`. A script builds the views
and gives the root one to the window:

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

- A view is held through a reference (`?*c.PULabel`). A reference a function returns is the
  caller's, released once (`c.pandaui_view_release`); one passed to a function is lent for the
  call. The view lives while anything holds it — a reference, the view it is in, the window.
- A reference to a class is one to its base classes: `panda.as(c.PUView, title)`. The header
  has a function for every class and each of its bases (`c.pandaui_label_as_view`), and
  `panda.as` finds it by the two types; a class the object is not derived from does not
  compile. The other way a view is asked what it is — the cell a callback of a list is given,
  what a press found: `panda.as(c.PULabel, cell)` is the same reference as one to a label, or
  null when the view is no label (`if (panda.as(c.PULabel, cell)) |label| …`). Nothing more is
  held by it and nothing is released.
- A list of references comes out like every list, and each reference in it is the caller's:
  released one by one, then the items — for which Zig wants the cast of a pointer to pointers
  said, `c.pandaui_list_release(@ptrCast(views.items))`.
- A callback is a function of the C calling convention with a `context`. One the library keeps
  (the action of a button) may have a `release`, called once when the library lets the callback
  go — the place to free a context that was allocated for it. The script itself is a context
  that needs none, as long as its views are gone with it: `shutdown` above.
- Changes made inside `c.pandaui_animate` are animated:

  ```zig
  fn grow(view: ?*anyopaque) callconv(.c) void {
      c.pandaui_view_set_scale(@ptrCast(view), 1.2);
  }

  fn bounce(view: ?*c.PUView) void {
      const spring = c.pandaui_animation_spring(0.35, 0.4);
      defer c.pandaui_animation_release(spring);
      c.pandaui_animate(spring, .{ .context = view, .invoke = grow }, .{});
  }
  ```

### A view of one's own

A view that draws by itself, takes the pointer or the keys itself, or says its own size is what
a class derived from `View` is in C++. In Zig, as in C, it is a `View` made from a table of its
methods, `c.PUViewMethods`: every method is given the `self` the view was made with, and then
the view.

```zig
const std = @import("std");
const panda = @import("panda");
const c = panda.c;

/// A meter: a bar that a press sets. What the view keeps is the `self` its methods are given.
const Meter = struct {
    value: f32 = 0.5, // from 0 to 1

    /// An entry that is left out is the method of View itself.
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

What each method is for — the drawing, the size, the subviews placed by hand, the pointer — is
said in [The UI of a game](ui.md), "A view of one's own", and the header has a word on every
entry of the table. In Zig:

- The view owns `self`: the function given last is called once, when the view goes. `self`
  keeps no reference to the view — a method is given it. A view made so is a `View` everywhere
  else: added to a view, laid out, animated; `c.pandaui_view_methods_self(view)` gives its
  `self` back, and null for a view that has none.
- A method that does a part of the work calls the one of its class for the rest:
  `c.pandaui_view_base_<method>(view, …)`, one for every entry.
- A class derived from another class than `View` — a button of one's own — is that class with
  the methods of a table over the ones it has. `c.pandaui_view_begin_with_methods` says that
  the next view the thread makes, by a constructor of any class, is one; the rest is as above.
  The states of a control are in the table as well:

  ```zig
  /// A button that sinks a little under a finger.
  const Sinking = struct {
      const methods: c.PUViewMethods = .{ .set_highlighted = setHighlighted };

      fn create(title: []const u8) ?*c.PUButton {
          c.pandaui_view_begin_with_methods(&methods, null, null); // it needs no `self`
          return panda.call(c.pandaui_button_create_with_title, .{title});
      }

      fn setHighlighted(_: ?*anyopaque, control: ?*c.PUControl, highlighted: bool) callconv(.c) void {
          c.pandaui_control_base_set_highlighted(control, highlighted);
          const quick = c.pandaui_animation_ease_out(0.1);
          defer c.pandaui_animation_release(quick);
          const changes = if (highlighted) &sink else &rise;
          c.pandaui_animate(quick, .{ .context = control, .invoke = changes }, .{});
      }

      fn sink(control: ?*anyopaque) callconv(.c) void {
          c.pandaui_view_set_scale(@ptrCast(control), 0.96);
      }

      fn rise(control: ?*anyopaque) callconv(.c) void {
          c.pandaui_view_set_scale(@ptrCast(control), 1);
      }
  };
  ```

- The size of a view with views in it starts from what they need, which is what
  `c.pandaui_view_base_intrinsic_content_size(view)` says. `c.pandaui_view_no_intrinsic_metric()`
  in a direction leaves it to them.
- `c.pandaui_view_get_context(view)` is the window the view is in, null while it is in none. The
  renderer of a window is the functions `c.pandaui_ui_renderer_…`, which take it.

What is not a script is plain Zig: a file of `src/` the scripts import.

## Building

The editor builds the package and links it into the script library (`build`, or Play after a
change); an export builds the same package into the game ([Exporting a game](export.md)). The
build needs zig 0.17 ([ziglang.org](https://ziglang.org/download/)).

| File | What it is |
| --- | --- |
| `build.zig` | the build of the scripts: it calls `addScripts` of `sdk/panda_build.zig` and is given the module of the sources, to which the packages the project uses are added |
| `Scripts/<ProjectName>/src/root.zig` | the list of the scripts |
| `Scripts/<ProjectName>/sdk/` | the Zig of the PandaSDK the project is built with — the build of the scripts, the module `panda`, the headers: the build of the project writes it anew, it is not edited and not committed |
| `Scripts/<ProjectName>/CMakeLists.txt` | `panda_add_scripts(<ProjectName> LANGUAGE zig)`: runs `zig build` and links what it made |

After the scripts were built once (`sdk/` is there), the tools of Zig work from the folder of
the project: `zig build check` compiles the scripts, `zig fmt Scripts/<ProjectName>/src` formats
them. A Zig language server (zls) finds the package the same way: it completes the API of the
engine (`panda.`, `c.`) and, when a file is saved, shows the errors of the compiler (it runs
that `check`). What zig builds by hand (`zig-out`) is not what the game runs: the game is built
by the editor.

A package of Zig is added as in any package — `zig fetch --save <url>` writes it into a
`build.zig.zon` — and given to the scripts in `build.zig`:

```zig
const game = sdk.addScripts(b);
game.addImport("zmath", b.dependency("zmath", .{}).module("root"));
```

The scripts are built for the platform of the game: zig is told the target — the machine of
the build for the editor, the platform of an export for a game (macOS, Windows, Linux, iOS and
its simulator) — and builds for each of them from any machine, with nothing more to install.
The build for Windows has not been run on a Windows machine yet.
