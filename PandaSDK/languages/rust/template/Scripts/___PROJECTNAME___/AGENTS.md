# The scripts of ___PROJECTNAME___: Rust

The scripts of the game are Rust: the crate of this folder (`Cargo.toml`, `src/`), built by
cargo with the crates of the PandaSDK — `bamboo` (the game API, scripts and their fields) and
`pandaui` (the interface of the game). How all of it is written in Rust: PandaSDK
`docs/reference/languages/rust.md`; when each method is called and what a field may be:
`docs/reference/scripts.md` and `fields.md`.

```rust
use bamboo::*;

#[derive(Default)]
pub struct MoveScript {
    entity: EntityHandle, // the entity the script is on: written by the engine
    speed: f32,
    target: EntityHandle,
    frames: Vec<TextureHandle>,
}

// What the inspector shows and a world keeps.
script!(MoveScript { speed, target, frames });

impl Script for MoveScript {
    fn update(&mut self, delta_time: f32) {
        TransformComponentAPI::translate(self.entity, Vec3::new(self.speed * delta_time, 0.0, 0.0));
    }
}
```

- A structure that implements `Script` is a script: its name is the `name` of the script in a
  world. It has `#[derive(Default)]` — the engine makes it so — and a member
  `entity: EntityHandle`. A new script is a module of its own (`mod move_script;` in
  `src/lib.rs`) named in the list of the project: `bamboo::scripts![…]` in `src/lib.rs`.
- `script!(Type { members })` publishes members: the inspector shows them and a world keeps
  them. A field is an `i32`, an `f32`, a handle (`EntityHandle`, `TextureHandle`,
  `MaterialHandle`, `WorldHandle`, `FontHandle`, `MeshHandle`, a handle of a module such as
  `AudioClipHandle`) or a `Vec` of one of them. The world is the only source of its value. A
  script without fields is still described: `script!(Type {});`.
- The methods of `Script`: `start`, `fixed_update`, `update`, `late_update`,
  `begin_collision_touch`, `end_collision_touch`, `begin_sensor_overlap`, `end_sensor_overlap`,
  `on_application_focus`, `on_application_pause`, `shutdown`; `const ORDER` says which scripts
  are called first.
- The API has the names of the C++ API in the case of Rust:
  `Bamboo::WorldAPI::findByTag("Player")` is `WorldAPI::find_by_tag("Player")`, `Key::SPACE` is
  `Key::Space`. `Logger::info`, `::warning`, `::error` write the log of the game.
- The interface of the game is views of PandaUI, a library made after UIKit: its classes, their
  names and what they mean are those of UIKit, in the case of Rust (`view.set_alpha(0.5)`). The
  root view is given to the window in `start` and taken back in `shutdown`:
  `Window::main().set_root_view(Some(&view))`. It needs the line of `pandaui` in `Cargo.toml`.
  PandaSDK `docs/reference/interface.md`.
- A panic inside a method of a script does not stop the game: the log names the method and the
  place, and the method is left.
- A crate the scripts use is added in the `Cargo.toml` of this folder.
- `sdk/` holds the crates of the PandaSDK the project is built with: the build writes it anew,
  it is not edited and not committed.
- `Cargo.toml` at the root of the project makes the project a workspace, so `cargo check`,
  `cargo clippy`, `cargo fmt` and rust-analyzer work from the root (after the scripts were built
  once); `cargo doc --open` shows the API. The game itself is built by the editor (`build`).
