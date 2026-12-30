# Rust

The scripts are a crate, `Scripts/<ProjectName>/`, with `bamboo` (the game) and `pandaui` (the
interface).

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

- The structure is the script, its name is the name of the script.
- It has `entity: EntityHandle`, written by the engine, and is made by `Default`.
- `const ORDER: i32 = 5;` in the `impl`: a lower order is called first, 0 is the usual one.
- Every script is named once in `src/lib.rs`:

```rust
mod move_script;
mod spawner;

bamboo::scripts![move_script::MoveScript, spawner::Spawner];
```

- The other functions, each with `&mut self`: `fixed_update(step_time: f32)`,
  `late_update(delta_time: f32)`, `begin_collision_touch(other: EntityHandle)`, `end_collision_touch`,
  `begin_sensor_overlap(sensor: EntityHandle)`, `end_sensor_overlap`,
  `on_application_focus(focused: bool)`, `on_application_pause(paused: bool)`, `shutdown`.

## Fields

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

A script without fields is described too: `script!(Type {});`. The value comes from the world before
`start`; the one of `Default` lasts only until then. `handle.is_valid()` asks whether a handle names
anything, `handle.id()` is its number.

## The API

| C++ | Rust |
|---|---|
| `WorldAPI::findByTag("Player")` | `WorldAPI::find_by_tag("Player")` |
| `TransformComponentAPI::setPosition(e, p)` | `TransformComponentAPI::set_position(e, p)` |
| `Input::isKeyPressed(Key::SPACE)` | `Input::is_key_pressed(Key::Space)` |
| `EntityAPI::getScript<Coin>(e)` | `EntityAPI::get_script::<Coin>(e)` |
| `Vec3(1, 2, 3)` | `Vec3::new(1.0, 2.0, 3.0)` |
| `LOG_INFO("%d", lives)` | `Logger::info(format!("{lives}"))` |
| `std::vector<EntityHandle>` | `Vec<EntityHandle>` |

- **Names** are those of C++ in snake case. An overload says what more it takes:
  `WorldAPI::instantiate_position(original, position)`. There are no defaults: the comment names them.
- **A parameter the function writes to** is `&mut`: `Input::try_get_touch(0, &mut touch)`.
- **Another script** is lent while the value lives: `if let Some(mut coin) = … { coin.take(); }`. One
  holder at a time, so use it and let it go: kept in a member, it leaves the script without its
  `update`. A script that runs now, such as the one that asks, is not given: `None`, and the log
  says why the first time.
- **A panic** in a script, a refused call included, ends that function and not the game: the log names
  the script and the line.
- **Threads.** Everything runs on the thread of the scripts. Heavy work goes to another one; it takes
  what it needs by `move` and calls nothing but its context, `Math` and the log:
  `Async::compute(&AsyncJobDesc::new(), |_| heavy(), |found| show(found));`
- `cargo doc --open` shows all of it.

## Interface

The line of `pandaui` in `Cargo.toml` waits to be uncommented. What the views are:
[Interface](../interface.md).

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

- A view is a reference: `clone` makes one more, and it lives while something holds it.
- A `&Label` goes where a `&View` is asked for. Down: `Label::try_from(view)`.
- A property is `alpha()` and `set_alpha(0.5)`. Lengths and colors take `into()`:
  `view.layout().set_width(120.0.into())`.
- A closure takes what it needs by `move`; it cannot borrow the script. Share a state by `Rc`, and give
  a closure of a view a `Weak`.
- `animate(&Animation::spring(0.35, 0.4), || title.set_scale(1.2), None);`

## A view of your own

A value that implements `ViewMethods`. A method you leave out is the one of `View`.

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

- The view owns the value and lends it back: `meter.methods::<Meter>()`.
- A method takes `&self`: what it changes is in a `Cell` or a `RefCell`.
- `view.base_<method>(…)` is the method of the class, for the rest of the work.
- A button of your own: `View::derived(methods, || Button::with_title(title))`. Its states are methods
  too (`set_highlighted`).

## Building

| File | |
|---|---|
| `Scripts/<ProjectName>/Cargo.toml` | the crate: add dependencies here |
| `Scripts/<ProjectName>/src/lib.rs` | the modules and the list of the scripts |
| `Cargo.toml` at the root | a workspace, so that the tools work from the root; `[profile.*]` goes here |

- Rust 1.85 or newer ([rustup.rs](https://rustup.rs)). The Windows build has not been run on a Windows
  machine yet.
- For another platform add its standard library once: `rustup target add aarch64-apple-ios
  aarch64-apple-ios-sim`.
- A crate that needs a library of the system: [Libraries](../build.md#libraries).
- After the first build `cargo check`, `cargo clippy`, `cargo fmt` and rust-analyzer work from the root.
