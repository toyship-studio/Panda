# PandaUI in Rust

`use pandaui::*`. The crate is `crate/` (`Cargo.toml` and `src/lib.rs`, by hand) with two written modules:
`generated.rs`, the API, and `runtime.rs`, what it stands on. It has no dependency and links nothing: the
program is linked with `CPandaUI`. Edition 2021, Rust 1.85. What all this is for:
[the overview](../README.md).

- **A class** is a structure with one reference: `clone` gives one more to the same object, `Drop` releases it.
  It dereferences to its base class, so a `&Label` goes where a `&View` is asked for; the other way is
  `Label::try_from(view)`. `is_same` compares objects.
- **A closure** is kept by the library (`set_on_click(impl Fn(&Button) + 'static)`) and dropped when it lets
  go; `clear_on_click()` takes it back. One the call itself runs is an `impl FnMut()`.
- **Names** are in snake case: a getter by its property (`rotation()`, `is_hidden()`), a setter `set_…`; `new`,
  and `Label::with_text` for the other constructors. Overloads are named as in C, a word of the language gets
  an underscore (`type_`).
- **Every argument is written**: Rust has no defaults, and the comment says what C++ would take.
- A namespace is an `enum` without cases, a handle a structure that implements `Handle`, a list a `Vec`, a
  parameter that is written to `&mut`, a set of flags a structure with constants.
- `src/lib.rs` adds the conversions: `120.0.into()` is a length, a plain color a color of the theme.
- **A view of one's own** is a value with the trait `ViewMethods`: `View::with_methods(dial)`, read back by
  `view.methods::<Dial>()`. A method takes `&self`, so what it changes is in a `Cell`; `view.base_draw(bounds)`
  is the rest of the work. A button of one's own is `View::derived(methods, || Button::with_title("Play"))`.
- **A failed call is a mistake of the program** and panics with the message of the library. A panic inside a
  closure does not cross into the library.
- The crate checks once that the library was made from the same description, and panics when it was not.

`Generate.cmake` puts the crate together in the build tree and runs `cargo check --offline` where cargo is
found. A package carries it as sources, and a program takes it by its path.
