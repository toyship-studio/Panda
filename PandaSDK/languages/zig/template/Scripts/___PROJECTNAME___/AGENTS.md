# The scripts of ___PROJECTNAME___: Zig

The scripts of the game are Zig (0.17): the sources of `src/`, built by zig (`build.zig` at the
root of the project) with the module `panda` of the PandaSDK. In `.Panda/sdk/docs/reference/`:
how all of it is written in Zig — `languages/zig.md`; when each method is called and what a field
may be — `scripts.md`, `fields.md`.

```zig
const std = @import("std");
const panda = @import("panda");
const c = panda.c;
const MoveScript = @This();

entity: panda.Entity = 0, // the entity the script is on: written by the engine
speed: f32 = 2,
target: panda.Entity = 0,
frames: []const c.BBTextureHandle = &.{},

// What the inspector shows and a world keeps.
pub const fields = .{
    .speed = panda.float,
    .target = panda.entity,
    .frames = panda.list(panda.texture),
};

pub fn update(self: *MoveScript, delta_time: f32) void {
    c.bamboo_transform_component_api_translate(self.entity, .{ .x = self.speed * delta_time });
}
```

- A structure that `scripts` of `src/root.zig` lists is a script: its name — of the file, for a
  file that is a structure — is the `name` of the script in a world. A new script is a file of
  its own, added to that list. It has `entity: panda.Entity = 0`, and every member has a default
  value: the engine makes the structure with them and writes `entity` and the fields.
- `pub const fields` publishes members: the inspector shows them and a world keeps them. The
  kinds: `panda.integer` (`i32`), `panda.float` (`f32`), `panda.entity`, `panda.texture`,
  `panda.material`, `panda.world`, `panda.font`, `panda.mesh` (the handle of that name),
  `panda.asset("audio")` (a handle of a module); `panda.list(kind)` is a slice of them,
  `[]const T`, whose memory is the engine's. The world is the only source of a value.
- The methods are the `pub fn`s of these names, each with the structure as its first
  parameter: `start`, `fixedUpdate`, `update`, `lateUpdate`, `beginCollisionTouch`,
  `endCollisionTouch`, `beginSensorOverlap`, `endSensorOverlap`, `onApplicationFocus`,
  `onApplicationPause`, `shutdown`; `pub const order` says which scripts are called first. A
  method may return an error: the log names it.
- The API is the C form of the game API and of the interface, as Zig reads the headers —
  `panda.c`: `Bamboo::Input::isKeyPressed(Key::SPACE)` is
  `c.bamboo_input_is_key_pressed(c.BB_KEY_SPACE)`. A text goes in as its bytes and their count,
  a list as its items and their count, and `panda.call` gives both from one value:
  `panda.call(c.bamboo_world_api_find_by_tag, .{"Player"})`. A reference to a view of any class
  is a reference to a view by `panda.as(c.PUView, label)`, and a view is asked what it is the
  same way: `panda.as(c.PULabel, view)` is null when it is no label. What a function returns
  for the caller to own is released by the function its type names (`c.bamboo_string_release`,
  `c.pandaui_view_release`). The headers are `include/CBamboo/CBamboo.h` and
  `include/CPandaUI/CPandaUI.h` of the PandaSDK, and their comments are those of the C++ API.
- The script of another entity is `panda.getScript(Coin, entity)`: a `*Coin`, or null when the
  entity has none.
- The interface of the game is views of PandaUI, a library made after UIKit: its classes, their
  names and what they mean are those of UIKit, and what is `view.alpha = 0.5` there is
  `c.pandaui_view_set_alpha(view, 0.5)` here. The root view is given to the window in `start` and
  taken back in `shutdown`: `c.pandaui_window_set_root_view(window, view)` (`interface.md` of the
  same folder).
- `std.log` writes the log of the game: `std.log.info("{d} coins", .{count})`.
- A panic — a failed `unreachable`, an index out of range, an overflow in a build with safety —
  stops the program: the editor, while the game plays in it.
- A package the scripts use is named in `build.zig.zon` and added in `build.zig`, both at the root
  of the project. cmake runs zig and links what it made (`CMakeLists.txt`); the game itself is
  described by `Export/CMakeLists.txt`.
- `sdk/` is the Zig of the PandaSDK the project is built with — the build of the scripts, the
  module `panda`, the headers: the build of the project writes it anew, it is not edited and
  not committed. With it there — after the scripts were built once — zig and a Zig language
  server (zls) work from the root of the project: `zig build check` compiles the scripts,
  `zig fmt Scripts/___PROJECTNAME___/src` formats them.
