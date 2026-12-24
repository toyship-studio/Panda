//! PandaUI for Rust: the views, the controls and the animations of the library.
//!
//! ```ignore
//! use pandaui::*;
//!
//! let title = Label::with_text("Hello");
//! let button = Button::with_title("Press");
//! button.set_on_click(|button| button.set_title("Pressed", ControlState::NORMAL));
//!
//! let stack = StackView::vertical(8.0);
//! stack.add_subview(&title);
//! stack.add_subview(&button);
//! Window::main().set_root_view(Some(&stack));
//! ```
//!
//! A view is a reference to an object of the library: cloning it gives one more reference to
//! the same view, and the view lives while anything holds it — a value here, the view it is in,
//! the window. A class holds its base class and dereferences to it: what a `View` has is called
//! on a `Label`, and a `&Label` is passed where a `&View` is asked for. The other way an object
//! is asked which class it is of: `Label::try_from(view)`.
//!
//! Everything is called on the thread that runs the interface. A call the library refuses is a
//! mistake of the program and panics with what the library said; a panic inside a closure the
//! library calls later — the action of a button — is reported and does not stop the interface.
//!
//! The API itself is the module the build of the bindings writes from the description of the
//! library (`generated.rs`, next to this file): the names are those of the C++ API in the case
//! of Rust.

// What the build writes from the description of the library: `cargo fmt` of a project leaves
// it as it was written.
#[rustfmt::skip]
mod generated;
#[rustfmt::skip]
mod runtime;

pub use generated::*;

// Two colors are equal when they are one color: the same one of the theme or the same plain one
// (`ThemeColor::is_equal`) — not two that happen to look alike in the theme of the moment.
impl PartialEq for ThemeColor {
    fn eq(&self, other: &ThemeColor) -> bool {
        self.is_equal(other)
    }
}

// The conversions C++ makes by itself. A length is so many points unless it says otherwise:
// `layout.set_width(120.0.into())`.
impl From<f32> for Length {
    fn from(points: f32) -> Length {
        Length::points(points)
    }
}

// One radius is that of every corner: `renderer.draw_rounded_rect(bounds, 8.0.into(), color)`.
impl From<f32> for CornerRadii {
    fn from(radius: f32) -> CornerRadii {
        CornerRadii::new(radius)
    }
}

// A plain color where a color of the theme may stand: it does not follow the theme.
impl From<Color> for ThemeColor {
    fn from(color: Color) -> ThemeColor {
        ThemeColor::with_color(color)
    }
}
