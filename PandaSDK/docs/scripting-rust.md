# Scripts in Rust

A project whose `"language"` is `rust` (`.Panda/project.json`) is written in Rust: its scripts,
the screens of the game and every other module of it. What a script and a field are, when each
method is called and what the inspector does with a field is said in [Scripting](scripting.md),
and holds here word for word; this page is how it is written in Rust.

The scripts are a crate, `Scripts/<ProjectName>/` (`Cargo.toml`, `src/`), built by cargo with
two crates of the PandaSDK: `bamboo` (the game API, scripts and their fields) and `pandaui`
(the interface of a game).

## A script

```rust
use bamboo::*;

#[derive(Default)]
pub struct MoveScript {
    entity: EntityHandle, // the entity the script is on: written by the engine
    speed: f32,
    lives: i32,
    travelled: f32, // what the script keeps for itself
}

// What the inspector shows and a world keeps.
script!(MoveScript { speed, lives });

impl Script for MoveScript {
    fn start(&mut self) {
        Logger::info(format!("{} starts with {} lives", EntityAPI::get_name(self.entity), self.lives));
    }

    fn update(&mut self, delta_time: f32) {
        let step = self.speed * delta_time;
        TransformComponentAPI::translate(self.entity, Vec3::new(step, 0.0, 0.0));
        self.travelled += step;
    }
}
```

- A structure that implements `Script` and is described with `script!` is a script, and the
  name of the structure is the `name` of the script in a world.
- The scripts of the project are listed once, in the root of the crate (`src/lib.rs`); a new
  script is a module and a name in that list:

  ```rust
  mod move_script;
  mod spawner;

  bamboo::scripts![move_script::MoveScript, spawner::Spawner];
  ```

  A structure that is left out of the list is no script of the game, and the compiler warns
  that it is never constructed.
- The structure has a member `entity: EntityHandle`: the engine writes the entity the script is
  on into it.
- The engine makes a script, for an entity that has it, by `Default` — `#[derive(Default)]`, or
  an `impl Default` that gives the members their first values — and drops it after `shutdown`.
- The methods of `Script`, all optional: `start`, `fixed_update(step_time: f32)`,
  `update(delta_time: f32)`, `late_update(delta_time: f32)`,
  `begin_collision_touch(other: EntityHandle)`, `end_collision_touch`,
  `begin_sensor_overlap(sensor: EntityHandle)`, `end_sensor_overlap`,
  `on_application_focus(focused: bool)`, `on_application_pause(paused: bool)`, `shutdown`.
  Each takes `&mut self`.
- The scripts of a lower order are called first: `const ORDER: i32 = 5;` in the `impl`. The
  order is 0 unless a script says otherwise.

## Fields

`script!(Type { members })` publishes members of the structure: they appear in the inspector
and get their values from the world.

```rust
#[derive(Default)]
pub struct Spawner {
    entity: EntityHandle,
    period: f32,                // a number: f32 or i32
    target: EntityHandle,       // an entity of the world
    enemy: WorldHandle,         // an asset: a texture, a material, a mesh, a world, a font
    clip: AudioClipHandle,      // an asset of a kind a module brings
    levels: Vec<WorldHandle>,   // a list of any of them
    delays: Vec<f32>,
    since_last: f32,            // not named below: the script's own
}

script!(Spawner { period, target, enemy, clip, levels, delays });
```

- A script without fields is described too: `script!(Type {});`.
- The inspector shows `period` as Period and `first_level` as First Level. The world is the
  only source of the value: the engine writes every field before `start`, and a field the world
  does not list is written as zero — what `Default` gives is what the member holds until then.
- A member of a type that cannot be a field does not compile: the compiler says which one.
- A handle of an asset comes from a field and from nowhere else: it has no constructor from a
  number (`handle.id()` reads the number — for a log, for a save file). An `EntityHandle` is
  the id of an entity and is made from one: `EntityHandle::new(42)`. `handle.is_valid()` says
  whether a handle names anything.

## The API

The API is the C++ API of [Scripting](scripting.md) and of the headers, in the case of Rust:

| C++ | Rust |
| --- | --- |
| `WorldAPI::findByTag("Player")` | `WorldAPI::find_by_tag("Player")` |
| `TransformComponentAPI::setPosition(entity, position)` | `TransformComponentAPI::set_position(entity, position)` |
| `Input::isKeyPressed(Key::SPACE)` | `Input::is_key_pressed(Key::Space)` |
| `Vec3(1, 2, 3)` | `Vec3::new(1.0, 2.0, 3.0)` |
| `LOG_INFO("lives: %d", lives)` | `Logger::info(format!("lives: {lives}"))` |
| `std::vector<EntityHandle>` | `Vec<EntityHandle>` |

- A function is `Class::function` in snake case, a structure has the members of the C++ one in
  snake case and `new` with all of them, a value of an enumeration is in camel case
  (`Key::LeftShift`), a set of flags has `|` and `contains`.
- Of the functions C++ overloads the first has the plain name and the others say what they
  take that it does not: `WorldAPI::instantiate(original)`,
  `WorldAPI::instantiate_position(original, position)`,
  `WorldAPI::instantiate_world_position(world, position)`. Every argument is written: Rust has
  no defaults, and the comment of a function says what C++ gives an argument left out.
- A parameter the function writes to is `&mut`:
  `let mut touch = InputTouch::default(); if Input::try_get_touch(0, &mut touch) { … }`.
- `Logger::info`, `Logger::warning` and `Logger::error` write the log — the Output panel of the
  editor, the console of a game.
- A job of `Async` works on a worker thread and completes on the main one. `Async::run` takes
  the two as plain closures; `Async::compute` hands what the work returned to the completion:
  `Async::compute(&AsyncJobDesc::new(), |_| heavy(), |found| show(found));`. The work is
  `Send`: it takes what it needs by `move` and calls nothing of the engine but the context of
  its job, `Math` and the log.
- The modules of the project add their own API the same way (`CharacterMoverAPI`,
  `AudioSourceComponentAPI`).
- `cargo doc --open` at the root of the project shows all of it with the comments of the C++
  API.

Everything of the API, a script and the interface is called on one thread, the one that calls
the methods of the scripts: a thread the project starts computes and hands its result over.

A call the engine refuses is a mistake of the program and panics with what the engine said. A
panic inside a method of a script — that one, an index out of range, an `unwrap` of nothing —
does not stop the game or the editor: the log names the script, the method and the place in the
sources, and the method is left where it was.

## The interface

The interface of a game is views of PandaUI ([The UI of a game](ui.md)), in the crate
`pandaui`; the `Cargo.toml` of the scripts has its line, commented out until a project shows an
interface. A script builds the views and gives the root one to the window:

```rust
use bamboo::*;
use pandaui::{Button, Font, Label, StackView, TextAlignment, Window};

#[derive(Default)]
pub struct Menu {
    entity: EntityHandle,
    first_level: WorldHandle,
}

script!(Menu { first_level });

impl Script for Menu {
    fn start(&mut self) {
        let title = Label::with_text("Hello");
        title.set_font(Font::bold_system_font(28.0));
        title.set_text_alignment(TextAlignment::Center);
        let play = Button::with_title("Play");
        let first_level = self.first_level;
        play.set_on_click(move |_| WorldAPI::load(first_level));

        let column = StackView::vertical(12.0);
        column.layout().set_padding(24.0);
        column.add_arranged_subview(&title);
        column.add_arranged_subview(&play);
        Window::main().set_root_view(Some(&column));
    }

    fn shutdown(&mut self) {
        Window::main().set_root_view(None);
    }
}
```

- A view is a reference to an object of the library: `clone` gives one more reference to the
  same view, and the view lives while anything holds it — a value, the view it is in, the
  window.
- A class dereferences to its base class: what a `View` has is called on a `Label`, and a
  `&Label` is passed where a `&View` is asked for. The other way an object is asked which class
  it is of: `Label::try_from(view)`.
- A property is a pair, `alpha()` and `set_alpha(0.5)`. A number is a length and the radius of
  all four corners, and a color is a color of the theme where one is asked for, with `into()`:
  `view.layout().set_width(120.0.into())`.
- A closure the library keeps (the action of a button) is `'static`: it takes what it needs by
  `move` — a handle, a clone of a view, an `Rc` of the state it shares with the script. It
  cannot borrow the script. A closure a view holds that holds the view keeps both alive: it
  takes a `Weak` of the state, or the closure is taken back with the `clear_…` of its setter
  (`button.clear_on_click()`).
- Changes made inside `animate` are animated:

  ```rust
  animate(&Animation::spring(0.35, 0.4), || title.set_scale(1.2), None);
  ```

### A view of one's own

A view that draws by itself, takes the pointer or the keys itself, or says its own size is what
a class derived from `View` is in C++. In Rust it is a `View` made with a value of its methods:
a structure that implements the trait `ViewMethods`.

```rust
use std::cell::Cell;

use pandaui::{Color, Point, PointerEvent, Rect, Size, View, ViewMethods};

/// The methods of a meter: a bar that a press sets.
struct Meter {
    value: Cell<f32>,
}

impl ViewMethods for Meter {
    fn intrinsic_content_size(&self, _view: &View) -> Size {
        Size::new(160.0, 12.0)
    }

    fn draw(&self, view: &View, bounds: Rect) {
        let Some(context) = view.context() else {
            return;
        };
        let renderer = context.renderer();
        let Size { width, height } = bounds.size;
        let radius = (height / 2.0).into();
        renderer.draw_rounded_rect(bounds, radius, Color::new(1.0, 1.0, 1.0, 0.15));
        let bar = Rect::new(Point::new(0.0, 0.0), Size::new(width * self.value.get(), height));
        renderer.draw_rounded_rect(bar, radius, Color::new(0.25, 0.62, 0.98, 1.0));
    }

    fn pointer_down(&self, view: &View, event: &mut PointerEvent) -> bool {
        let share = event.location_in_view(Some(view)).x / view.bounds().size.width;
        self.value.set(share.clamp(0.0, 1.0));
        view.set_needs_display();
        true
    }
}

fn make_meter() -> View {
    View::with_methods(Meter {
        value: Cell::new(0.5),
    })
}
```

What each method is for — the drawing, the size, the subviews placed by hand, the pointer — is
said in [The UI of a game](ui.md), "A view of one's own". In Rust:

- The view owns the value of its methods — it is dropped when the view goes — and lends it
  back: `meter.methods::<Meter>()` is an `Option<&Meter>`. The value keeps no reference to the
  view: every method is given it. A view made so is a `View` everywhere else: added to a view,
  laid out, animated.
- A method that is not written is the method of `View` itself, and one that is calls
  `view.base_<method>(…)` for the rest of the work.
- A method takes `&self`: the library may call one while another runs — a view that takes the
  focus in its `pointer_down` is told so before that returns. What a view changes about itself
  is in a `Cell` or a `RefCell`.
- An object of another class with methods of one's own is `View::derived(methods, make)`: the
  closure makes the object with a constructor of its class and calls nothing else of the
  interface, the result is of that class and keeps `methods` as a view keeps its own, and
  `base_…` is the method of the class. The states of a control are methods as well:

  ```rust
  /// A button that sinks a little under a finger.
  struct Sinking;

  impl ViewMethods for Sinking {
      fn set_highlighted(&self, control: &Control, highlighted: bool) {
          control.base_set_highlighted(highlighted);
          let scale = if highlighted { 0.96 } else { 1.0 };
          animate(&Animation::ease_out(0.1), || control.set_scale(scale), None);
      }
  }

  fn make_sinking(title: &str) -> Button {
      View::derived(Sinking, || Button::with_title(title))
  }
  ```

- The size of a view with views in it starts from what they need, which is what
  `view.base_intrinsic_content_size()` says. `View::no_intrinsic_metric()` in a direction
  leaves it to them.
- `view.context()` is the window the view is in, `None` while it is in none.

What is not a script is plain Rust — a module of the crate, a screen built of views, the state
of a round. The scripts reach each other through such state: an `Rc<RefCell<…>>` they share, a
`thread_local!` of the crate.

## Building

The editor builds the crate and links it into the script library (`build`, or Play after a
change); an export builds the same crate into the game ([Exporting a game](export.md)). The
build needs cargo — Rust 1.85 or newer ([rustup.rs](https://rustup.rs)).

| File | What it is |
| --- | --- |
| `Scripts/<ProjectName>/Cargo.toml` | the crate of the scripts: a static library named `scripts`, the dependencies of the project — crates of crates.io are added as in any crate |
| `Scripts/<ProjectName>/src/lib.rs` | the modules and the list of the scripts |
| `Scripts/<ProjectName>/sdk/` | the crates `bamboo` and `pandaui` of the PandaSDK the project is built with: the build writes the folder anew, it is not edited and not committed |
| `Scripts/<ProjectName>/CMakeLists.txt` | `panda_add_scripts(<ProjectName> LANGUAGE rust)`: runs cargo and links what it made |
| `Cargo.toml` at the root | a workspace of the one crate, so that cargo and rust-analyzer work from the folder a project is opened by; `[profile.*]` sections are written here |
| `.cargo/config.toml` | where cargo run by hand keeps what it builds: `Scripts/<ProjectName>/target` |

After the scripts were built once (`sdk/` is there), the tools of Rust work from the root of the
project: `cargo check`, `cargo clippy`, `cargo fmt`, `cargo doc --open`, and rust-analyzer in an
editor (Zed, VS Code) completes and explains the API. What cargo builds by hand is not what the
game runs: the game is built by the editor.

The crate is built for the platform of the game: cargo is told the target — the machine of
the build for the editor, the platform of an export for a game. Rust needs the standard library
of a target that is not the machine it runs on, once: `rustup target add aarch64-apple-ios
aarch64-apple-ios-sim` for a phone and its simulator; the message of cargo names the one that is
missing. On Windows the target is the one of the compiler the game is linked by
(`x86_64-pc-windows-msvc`); that build has not been run on a Windows machine yet.
