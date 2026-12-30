//! The game API of Panda Engine for Rust: the scripts of a game, the fields they publish and
//! the calls of the engine.
//!
//! ```ignore
//! use bamboo::*;
//!
//! #[derive(Default)]
//! pub struct Rotator {
//!     entity: EntityHandle, // the entity the script is on: written by the engine
//!     speed: f32,
//!     target: EntityHandle,
//!     frames: Vec<TextureHandle>,
//!     turned: f32,
//! }
//!
//! // What the inspector shows and a world keeps.
//! script!(Rotator { speed, target, frames });
//!
//! impl Script for Rotator {
//!     fn update(&mut self, delta_time: f32) {
//!         let turn = self.speed * delta_time;
//!         self.turned += turn;
//!         TransformComponentAPI::rotate_euler(self.entity, Vec3::new(0.0, turn, 0.0));
//!     }
//! }
//!
//! // Once, in the root of the crate: the scripts of the project.
//! scripts![Rotator];
//! ```
//!
//! What a script and a field are is said once, for every language, in `docs/reference/scripts.md`
//! and `fields.md` of the SDK; how they are written in Rust — in `docs/reference/languages/rust.md`.
//! The API itself is the module the build of the bindings writes from the description of the
//! engine's API (`generated.rs`, next to this file): the names are those of the C++ API in the
//! case of Rust —
//! `Bamboo::Input::isKeyPressed(Key::SPACE)` is `Input::is_key_pressed(Key::Space)`.
//!
//! The engine calls a script on the main thread, and the API is called there. A call the engine
//! refuses is a mistake of the program and panics with what the engine said. A panic inside a
//! method of a script does not stop the game: it is written to the log — the Output panel of
//! the editor shows it with the place — and the method is left.

// What the build writes from the description of the library: `cargo fmt` of a project leaves
// it as it was written.
#[rustfmt::skip]
mod generated;
#[rustfmt::skip]
mod runtime;
mod script;

use std::sync::{Arc, Mutex};

pub use generated::*;
pub use script::{
    register, registration, FieldItem, FieldValue, Fields, Script, ScriptClass, ScriptRef,
};

impl Async {
    /// A job whose work computes a value on a worker and whose completion is given it on the
    /// main thread. A job that was canceled does not complete.
    ///
    /// ```ignore
    /// Async::compute(&AsyncJobDesc::new(), |_| (1..=1000).sum::<i32>(), |sum| Logger::info(format!("{sum}")));
    /// ```
    #[track_caller]
    pub fn compute<Value: Send + 'static>(
        desc: &AsyncJobDesc,
        work: impl Fn(AsyncContext) -> Value + Send + 'static,
        complete: impl Fn(Value) + 'static,
    ) -> AsyncJobHandle {
        // Written on the worker, read by the completion, which the scheduler runs only after
        // the work is over.
        let made = Arc::new(Mutex::new(None));
        let written = made.clone();
        Async::run(
            desc,
            move |context| {
                let value = work(context);
                *written
                    .lock()
                    .unwrap_or_else(|poisoned| poisoned.into_inner()) = Some(value);
            },
            Some(Box::new(move || {
                let value = made
                    .lock()
                    .unwrap_or_else(|poisoned| poisoned.into_inner())
                    .take();
                if let Some(value) = value {
                    complete(value);
                }
            })),
        )
    }
}

impl Logger {
    /// A line of the log of the game: the Output panel of the editor shows it.
    #[track_caller]
    pub fn info(message: impl AsRef<str>) {
        Logger::log(LoggerMessageType::Info, message.as_ref());
    }

    #[track_caller]
    pub fn warning(message: impl AsRef<str>) {
        Logger::log(LoggerMessageType::Warning, message.as_ref());
    }

    #[track_caller]
    pub fn error(message: impl AsRef<str>) {
        Logger::log(LoggerMessageType::Error, message.as_ref());
    }
}
