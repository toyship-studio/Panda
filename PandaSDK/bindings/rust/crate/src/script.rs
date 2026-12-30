// The scripts of a game written in Rust: what a script is, the fields it publishes, and how the
// engine is told of both — what Script, PANDA_FIELD and REGISTER_SCRIPT are for a project in C++
// (docs/reference/scripts.md and fields.md say what a script and a field are; that holds here word for word).
//
// The engine takes a class as a table of C (CBamboo/Scripts.h of the SDK): this file writes
// that table for a structure of Rust. BBScriptClass and BBScriptField below are the structures
// of that header, declared again for Rust — a change of the header is made here too, and the
// size of the table is checked against the one of the library when a class is registered.

use crate::generated::sys;
use crate::runtime;
use crate::{EntityAPI, EntityHandle, Handle, LoggerMessageType};
use core::any::TypeId;
use core::cell::{Cell, UnsafeCell};
use core::ffi::{c_char, c_void};
use core::ops::{Deref, DerefMut};
use core::ptr::NonNull;
use std::ffi::CString;
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::Once;

/// A script on an entity: a structure of the project, made by the engine for an entity that has
/// the script (`Default` says how). The frame calls, in this order: `fixed_update` before every
/// physics step (zero, one or several times a frame, always with the same step — the place for
/// forces, impulses and everything that drives the physics), then `update` and `late_update`
/// once a frame with the frame time (the place for input, cameras and everything that is
/// drawn). `on_application_focus(false)` — the game lost the input; `on_application_pause` — the
/// game is suspended and resumed. Every method is optional.
///
/// A structure is described as a script by [`script!`](crate::script) and told to the engine
/// by [`scripts!`](crate::scripts).
#[allow(unused_variables)]
pub trait Script: Default + 'static {
    /// The scripts of a lower order are called first.
    const ORDER: i32 = 0;

    /// Before the first update: the fields are written, the entity is known.
    fn start(&mut self) {}
    fn fixed_update(&mut self, step_time: f32) {}
    fn update(&mut self, delta_time: f32) {}
    fn late_update(&mut self, delta_time: f32) {}
    fn begin_collision_touch(&mut self, other: EntityHandle) {}
    fn end_collision_touch(&mut self, other: EntityHandle) {}
    fn begin_sensor_overlap(&mut self, sensor: EntityHandle) {}
    fn end_sensor_overlap(&mut self, sensor: EntityHandle) {}
    fn on_application_focus(&mut self, focused: bool) {}
    fn on_application_pause(&mut self, paused: bool) {}
    /// The script is no more: its entity is destroyed, or the world is left.
    fn shutdown(&mut self) {}
}

/// What [`script!`](crate::script) writes for a structure: where the entity of the script is
/// kept and which fields it publishes.
#[diagnostic::on_unimplemented(
    message = "`{Self}` is not described as a script",
    note = "write `script!({Self} {{ … }});` next to the structure, with the fields the inspector shows"
)]
pub trait ScriptClass: Script {
    #[doc(hidden)]
    fn entity_place(&mut self) -> &mut EntityHandle;

    #[doc(hidden)]
    fn publish(fields: &mut Fields<Self>);
}

/// Describes a structure as a script: names the fields it publishes — what the inspector shows
/// and a world keeps.
///
/// ```ignore
/// #[derive(Default)]
/// pub struct Rotator {
///     entity: EntityHandle,
///     speed: f32,
///     target: EntityHandle,
///     frames: Vec<TextureHandle>,
///     turned: f32, // its own: not shown, not kept
/// }
///
/// script!(Rotator { speed, target, frames });
/// ```
///
/// The structure has a field `entity: EntityHandle`: the engine writes the entity the script is
/// on into it. A published field is one value — an `i32`, an `f32` or a handle: an entity of
/// the world, a texture, a material, a mesh, a world, a font, an asset of a kind a module brings
/// (`AudioClipHandle`) — or a `Vec` of them.
///
/// The world is the only source of the value of a published field: the engine writes it before
/// `start`, and a field the world does not list is written as zero — what `Default` gives is
/// what the field holds until then.
#[macro_export]
macro_rules! script {
    ($class:ty { $($field:ident),* $(,)? }) => {
        impl $crate::ScriptClass for $class {
            fn entity_place(&mut self) -> &mut $crate::EntityHandle {
                &mut self.entity
            }

            fn publish(fields: &mut $crate::Fields<Self>) {
                $(fields.add(stringify!($field), |script: &mut Self| &mut script.$field);)*
                let _ = fields;
            }
        }
    };
}

/// The scripts of a project, told to the engine when it takes the library: written once, in
/// the root of the crate.
///
/// ```ignore
/// mod player;
/// mod rotator;
///
/// bamboo::scripts![player::Player, rotator::Rotator];
/// ```
///
/// Worlds name a script by the name of its structure.
#[macro_export]
macro_rules! scripts {
    ($($class:ty),* $(,)?) => {
        /// Called by the SDK once, when the engine takes the library.
        #[unsafe(no_mangle)]
        #[allow(non_snake_case)]
        pub extern "C" fn pandaRegisterScripts() {
            $crate::registration(|| {
                $($crate::register::<$class>();)*
            });
        }
    };
}

// ---- Fields

const FIELD_INTEGER: i32 = 0;
const FIELD_FLOAT: i32 = 1;
const FIELD_ENTITY: i32 = 2;
const FIELD_TEXTURE: i32 = 3;
const FIELD_MATERIAL: i32 = 4;
const FIELD_WORLD: i32 = 5;
const FIELD_FONT: i32 = 6;
const FIELD_MESH: i32 = 7;
const FIELD_ASSET: i32 = 8;

/// A value of a field crosses to the script as four bytes.
const FIELD_ITEM_SIZE: usize = 4;

/// One value of a published field: a number or a handle.
pub trait FieldItem: Sized + 'static {
    /// The type of a field of this value as worlds write it, and the kind of its assets when
    /// the value is a handle of a kind a module brings; none — a value of this type cannot be a
    /// field.
    #[doc(hidden)]
    fn field_type() -> Option<(i32, Option<&'static str>)>;

    /// The value of the four bytes the engine sent.
    ///
    /// # Safety
    ///
    /// `item` points at four bytes.
    #[doc(hidden)]
    unsafe fn read(item: *const u8) -> Self;
}

impl FieldItem for i32 {
    fn field_type() -> Option<(i32, Option<&'static str>)> {
        Some((FIELD_INTEGER, None))
    }

    unsafe fn read(item: *const u8) -> i32 {
        unsafe { (item as *const i32).read_unaligned() }
    }
}

impl FieldItem for f32 {
    fn field_type() -> Option<(i32, Option<&'static str>)> {
        Some((FIELD_FLOAT, None))
    }

    unsafe fn read(item: *const u8) -> f32 {
        unsafe { (item as *const f32).read_unaligned() }
    }
}

impl<Item: Handle> FieldItem for Item {
    fn field_type() -> Option<(i32, Option<&'static str>)> {
        if let Some(kind) = Item::constant("ASSET_KIND") {
            return Some((FIELD_ASSET, Some(kind)));
        }
        let field_type = match Item::NAME {
            "EntityHandle" => FIELD_ENTITY,
            "TextureHandle" => FIELD_TEXTURE,
            "MaterialHandle" => FIELD_MATERIAL,
            "WorldHandle" => FIELD_WORLD,
            "FontHandle" => FIELD_FONT,
            "MeshHandle" => FIELD_MESH,
            _ => return None,
        };
        Some((field_type, None))
    }

    unsafe fn read(item: *const u8) -> Item {
        Item::from_id(unsafe { (item as *const u32).read_unaligned() })
    }
}

/// What a published field holds: one value, or any number of them in their order.
#[diagnostic::on_unimplemented(
    message = "`{Self}` cannot be a field of a script",
    note = "a field is an `i32`, an `f32`, a handle (`EntityHandle`, `TextureHandle`, …) or a `Vec` of one of them"
)]
pub trait FieldValue: 'static {
    #[doc(hidden)]
    const LIST: bool;

    #[doc(hidden)]
    fn field_type() -> Option<(i32, Option<&'static str>)>;

    /// Takes the values the world holds for the field: `count` items of four bytes.
    ///
    /// # Safety
    ///
    /// `values` points at `count` items of four bytes, or `count` is 0.
    #[doc(hidden)]
    unsafe fn assign(&mut self, values: *const u8, count: usize);
}

impl<Item: FieldItem> FieldValue for Item {
    const LIST: bool = false;

    fn field_type() -> Option<(i32, Option<&'static str>)> {
        Item::field_type()
    }

    unsafe fn assign(&mut self, values: *const u8, count: usize) {
        if count > 0 {
            *self = unsafe { Item::read(values) };
        }
    }
}

impl<Item: FieldItem> FieldValue for Vec<Item> {
    const LIST: bool = true;

    fn field_type() -> Option<(i32, Option<&'static str>)> {
        Item::field_type()
    }

    unsafe fn assign(&mut self, values: *const u8, count: usize) {
        *self = (0..count)
            .map(|index| unsafe { Item::read(values.add(index * FIELD_ITEM_SIZE)) })
            .collect();
    }
}

/// The fields a class publishes, in the order they are named (written by
/// [`script!`](crate::script)).
pub struct Fields<Class> {
    class: &'static str,
    list: Vec<Field<Class>>,
}

struct Field<Class> {
    name: &'static str,
    field_type: i32,
    list: bool,
    kind: Option<&'static str>,
    assign: Assign<Class>,
}

/// Writes the items a world gives a field — where they start and how many — into an instance.
type Assign<Class> = Box<dyn Fn(&mut Class, *const u8, usize)>;

impl<Class: 'static> Fields<Class> {
    /// Publishes a field: `name` is how the inspector shows it and a world names it, `place` is
    /// where an instance keeps it.
    pub fn add<Value: FieldValue>(
        &mut self,
        name: &'static str,
        place: fn(&mut Class) -> &mut Value,
    ) {
        let Some((field_type, kind)) = Value::field_type() else {
            log(LoggerMessageType::Error, &format!("{}.{}: a handle of this type cannot be a field of a script — the field is not published.", self.class, name));
            return;
        };
        self.list.push(Field {
            name,
            field_type,
            list: Value::LIST,
            kind,
            assign: Box::new(move |script, values, count| unsafe {
                place(script).assign(values, count)
            }),
        });
    }
}

// ---- Registration

#[repr(C)]
struct BBScriptField {
    name: *const c_char,
    field_type: i32,
    list: bool,
    kind: *const c_char,
}

#[repr(C)]
struct BBScriptClass {
    name: *const c_char,
    order: i32,
    fields: *const BBScriptField,
    field_count: usize,
    context: *mut c_void,
    create: Option<unsafe extern "C" fn(*mut c_void, sys::BBEntityHandle) -> *mut c_void>,
    destroy: Option<unsafe extern "C" fn(*mut c_void)>,
    assign: Option<unsafe extern "C" fn(*mut c_void, u32, *const c_void, u32)>,
    methods: sys::BBScriptMethods,
}

unsafe extern "C" {
    fn bamboo_script_class_size() -> usize;
    fn bamboo_script_class_register(script_class: *const BBScriptClass);
    fn bamboo_script_at(entity: sys::BBEntityHandle, index: usize) -> *mut c_void;
}

/// What the engine is given of a class as the context of its table: kept as long as the library
/// is loaded.
struct Registered<Class> {
    name: &'static str,
    fields: Vec<Field<Class>>,
}

/// A script on an entity, as the engine holds it.
#[repr(C)]
struct Instance<Class: 'static> {
    /// The type of the script — the first thing here, whatever the class is: what tells the
    /// scripts of an entity apart ([`EntityAPI::get_script`]).
    kind: TypeId,
    class: &'static Registered<Class>,
    /// The script is held — a method of it runs, or a [`ScriptRef`] of it lives: nothing else
    /// is given it meanwhile.
    busy: Cell<bool>,
    /// The engine let the script go while it was held: it is dropped when it is let go of.
    doomed: Cell<bool>,
    script: UnsafeCell<Class>,
}

/// Lets go of a script that was held. One the engine let go meanwhile is dropped now.
///
/// # Safety
///
/// `instance` is one `create` made and the engine has not seen dropped, held by the caller.
unsafe fn release<Class: 'static>(instance: NonNull<Instance<Class>>) {
    let this = unsafe { instance.as_ref() };
    this.busy.set(false);
    if this.doomed.get() {
        runtime::guarded(|| drop(unsafe { Box::from_raw(instance.as_ptr()) }));
    }
}

/// Tells the engine of a class of scripts: worlds name it by the name of the structure. Called
/// by what [`scripts!`](crate::scripts) writes.
#[track_caller]
pub fn register<Class: ScriptClass>() {
    runtime::verified();
    let table = unsafe { bamboo_script_class_size() };
    if table != core::mem::size_of::<BBScriptClass>() {
        panic!(
            "Bamboo: the table of a script class is {} bytes in the crate and {} in the library (CBamboo/Scripts.h): they are of different versions of the SDK.",
            core::mem::size_of::<BBScriptClass>(),
            table
        );
    }
    let full = core::any::type_name::<Class>();
    let name: &'static str = full.rsplit("::").next().unwrap_or(full);
    let mut fields = Fields {
        class: name,
        list: Vec::new(),
    };
    Class::publish(&mut fields);

    // The names as C reads them, for the time of the call: the library copies them.
    let texts: Vec<(CString, Option<CString>)> = fields
        .list
        .iter()
        .map(|field| (text(field.name), field.kind.map(text)))
        .collect();
    let described: Vec<BBScriptField> = fields
        .list
        .iter()
        .zip(&texts)
        .map(|(field, (name, kind))| BBScriptField {
            name: name.as_ptr(),
            field_type: field.field_type,
            list: field.list,
            kind: kind
                .as_ref()
                .map_or(core::ptr::null(), |kind| kind.as_ptr()),
        })
        .collect();
    let class_name = text(name);
    let registered: &'static Registered<Class> = Box::leak(Box::new(Registered {
        name,
        fields: fields.list,
    }));
    let script_class = BBScriptClass {
        name: class_name.as_ptr(),
        order: Class::ORDER,
        fields: described.as_ptr(),
        field_count: described.len(),
        context: registered as *const Registered<Class> as *mut c_void,
        create: Some(create::<Class>),
        destroy: Some(destroy::<Class>),
        assign: Some(assign::<Class>),
        methods: sys::BBScriptMethods {
            start: Some(start::<Class>),
            fixed_update: Some(fixed_update::<Class>),
            update: Some(update::<Class>),
            late_update: Some(late_update::<Class>),
            begin_collision_touch: Some(begin_collision_touch::<Class>),
            end_collision_touch: Some(end_collision_touch::<Class>),
            begin_sensor_overlap: Some(begin_sensor_overlap::<Class>),
            end_sensor_overlap: Some(end_sensor_overlap::<Class>),
            on_application_focus: Some(on_application_focus::<Class>),
            on_application_pause: Some(on_application_pause::<Class>),
            shutdown: Some(shutdown::<Class>),
        },
    };
    unsafe { bamboo_script_class_register(&script_class) };
    runtime::check();
}

/// Runs the registration of the scripts of a library: what the engine calls when it takes the
/// library (written by [`scripts!`](crate::scripts)). From here on a panic of the library is
/// written to the log of the game.
pub fn registration(body: impl FnOnce()) {
    report_panics();
    runtime::guarded(body);
}

fn text(text: &str) -> CString {
    // A name of Rust has no zero in it.
    CString::new(text).unwrap_or_default()
}

// ---- What the engine calls

std::thread_local! {
    /// The method of a script that runs on this thread, for the report of its panic.
    static RUNNING: Cell<Option<(&'static str, &'static str)>> = const { Cell::new(None) };
}

/// Runs a method of the script behind the `self` the engine holds. The engine calls a script on
/// the main thread.
fn call<Class: ScriptClass>(
    instance: *mut c_void,
    method: &'static str,
    body: impl FnOnce(&mut Class, &Registered<Class>),
) {
    let Some(instance) = NonNull::new(instance as *mut Instance<Class>) else {
        return;
    };
    let this = unsafe { instance.as_ref() };
    let class = this.class;
    if this.busy.replace(true) {
        // What holds the script has it to itself: a method would hold it at the same time.
        static REPORTED: AtomicBool = AtomicBool::new(false);
        if !REPORTED.swap(true, Ordering::Relaxed) {
            log(LoggerMessageType::Error, &format!("{}.{} was called while the script is held — another method of it runs, or a ScriptRef of it is kept: the call is left out.", class.name, method));
        }
        return;
    }
    let before = RUNNING.replace(Some((class.name, method)));
    runtime::guarded(|| body(unsafe { &mut *this.script.get() }, class));
    RUNNING.set(before);
    unsafe { release(instance) };
}

unsafe extern "C" fn create<Class: ScriptClass>(
    context: *mut c_void,
    entity: sys::BBEntityHandle,
) -> *mut c_void {
    if context.is_null() {
        return core::ptr::null_mut();
    }
    let class: &'static Registered<Class> = unsafe { &*(context as *const Registered<Class>) };
    let mut made = core::ptr::null_mut();
    let before = RUNNING.replace(Some((class.name, "default")));
    runtime::guarded(|| {
        let mut script = Class::default();
        *script.entity_place() = EntityHandle::from_id(entity);
        let instance = Instance {
            kind: TypeId::of::<Class>(),
            class,
            busy: Cell::new(false),
            doomed: Cell::new(false),
            script: UnsafeCell::new(script),
        };
        made = Box::into_raw(Box::new(instance)) as *mut c_void;
    });
    RUNNING.set(before);
    made
}

unsafe extern "C" fn destroy<Class: ScriptClass>(instance: *mut c_void) {
    let Some(instance) = NonNull::new(instance as *mut Instance<Class>) else {
        return;
    };
    let this = unsafe { instance.as_ref() };
    if this.busy.get() {
        this.doomed.set(true);
        return;
    }
    runtime::guarded(|| drop(unsafe { Box::from_raw(instance.as_ptr()) }));
}

unsafe extern "C" fn assign<Class: ScriptClass>(
    instance: *mut c_void,
    field: u32,
    values: *const c_void,
    count: u32,
) {
    call::<Class>(instance, "fields", |script, class| {
        if let Some(field) = class.fields.get(field as usize) {
            // A list without items may come without an address: there is nothing to read then.
            let count = if values.is_null() { 0 } else { count as usize };
            (field.assign)(script, values as *const u8, count);
        }
    });
}

unsafe extern "C" fn start<Class: ScriptClass>(instance: *mut c_void) {
    call::<Class>(instance, "start", |script, _| script.start());
}

unsafe extern "C" fn fixed_update<Class: ScriptClass>(instance: *mut c_void, step_time: f32) {
    call::<Class>(instance, "fixed_update", |script, _| {
        script.fixed_update(step_time)
    });
}

unsafe extern "C" fn update<Class: ScriptClass>(instance: *mut c_void, delta_time: f32) {
    call::<Class>(instance, "update", |script, _| script.update(delta_time));
}

unsafe extern "C" fn late_update<Class: ScriptClass>(instance: *mut c_void, delta_time: f32) {
    call::<Class>(instance, "late_update", |script, _| {
        script.late_update(delta_time)
    });
}

unsafe extern "C" fn begin_collision_touch<Class: ScriptClass>(
    instance: *mut c_void,
    other: sys::BBEntityHandle,
) {
    call::<Class>(instance, "begin_collision_touch", |script, _| {
        script.begin_collision_touch(EntityHandle::from_id(other))
    });
}

unsafe extern "C" fn end_collision_touch<Class: ScriptClass>(
    instance: *mut c_void,
    other: sys::BBEntityHandle,
) {
    call::<Class>(instance, "end_collision_touch", |script, _| {
        script.end_collision_touch(EntityHandle::from_id(other))
    });
}

unsafe extern "C" fn begin_sensor_overlap<Class: ScriptClass>(
    instance: *mut c_void,
    sensor: sys::BBEntityHandle,
) {
    call::<Class>(instance, "begin_sensor_overlap", |script, _| {
        script.begin_sensor_overlap(EntityHandle::from_id(sensor))
    });
}

unsafe extern "C" fn end_sensor_overlap<Class: ScriptClass>(
    instance: *mut c_void,
    sensor: sys::BBEntityHandle,
) {
    call::<Class>(instance, "end_sensor_overlap", |script, _| {
        script.end_sensor_overlap(EntityHandle::from_id(sensor))
    });
}

unsafe extern "C" fn on_application_focus<Class: ScriptClass>(
    instance: *mut c_void,
    focused: bool,
) {
    call::<Class>(instance, "on_application_focus", |script, _| {
        script.on_application_focus(focused)
    });
}

unsafe extern "C" fn on_application_pause<Class: ScriptClass>(instance: *mut c_void, paused: bool) {
    call::<Class>(instance, "on_application_pause", |script, _| {
        script.on_application_pause(paused)
    });
}

unsafe extern "C" fn shutdown<Class: ScriptClass>(instance: *mut c_void) {
    call::<Class>(instance, "shutdown", |script, _| script.shutdown());
}

// ---- The script of another entity

/// A script of another entity, held for as long as this value lives: what
/// [`EntityAPI::get_script`] gives. It is read and written as the script itself.
///
/// It is used and let go, not kept in a member: while it lives nothing else is given the script —
/// asked for again it is not there, and the engine calls no method of it.
pub struct ScriptRef<Class: ScriptClass> {
    instance: NonNull<Instance<Class>>,
}

impl<Class: ScriptClass> Deref for ScriptRef<Class> {
    type Target = Class;

    fn deref(&self) -> &Class {
        unsafe { &*self.instance.as_ref().script.get() }
    }
}

impl<Class: ScriptClass> DerefMut for ScriptRef<Class> {
    fn deref_mut(&mut self) -> &mut Class {
        unsafe { &mut *self.instance.as_ref().script.get() }
    }
}

impl<Class: ScriptClass> Drop for ScriptRef<Class> {
    fn drop(&mut self) {
        unsafe { release(self.instance) };
    }
}

impl EntityAPI {
    /// The script of a class on an entity, and `None` when the entity has none — what
    /// `EntityAPI::getScript<T>` is in C++:
    ///
    /// ```ignore
    /// if let Some(mut coin) = EntityAPI::get_script::<Coin>(sensor) {
    ///     coin.take();
    /// }
    /// ```
    ///
    /// A script is held by one at a time. So `None` is also the answer for a script that is
    /// held now: the one that asks, one whose method called it, one a [`ScriptRef`] still names.
    /// The log of the game says so the first time it happens.
    #[track_caller]
    pub fn get_script<Class: ScriptClass>(handle: EntityHandle) -> Option<ScriptRef<Class>> {
        runtime::verified();
        let mut held = None;
        let mut index = 0;
        while let Some(instance) = NonNull::new(unsafe { bamboo_script_at(handle.id(), index) }) {
            // The scripts of a project are of this crate, and the type is the first thing of each.
            if unsafe { *(instance.as_ptr() as *const TypeId) } == TypeId::of::<Class>() {
                let instance = instance.cast::<Instance<Class>>();
                let this = unsafe { instance.as_ref() };
                if !this.busy.replace(true) {
                    return Some(ScriptRef { instance });
                }
                held = Some(this.class.name);
            }
            index += 1;
        }
        if let Some(class) = held {
            // Without a word it would read as an entity that has no such script.
            static REPORTED: AtomicBool = AtomicBool::new(false);
            if !REPORTED.swap(true, Ordering::Relaxed) {
                let place = core::panic::Location::caller();
                log(LoggerMessageType::Warning, &format!("EntityAPI::get_script::<{class}> at {}:{}:{} found the script held — a method of it runs, or a ScriptRef of it is kept: the answer is None.", place.file(), place.line(), place.column()));
            }
        }
        None
    }
}

// ---- Panics

/// A line of the log of the game written without a check of the call: for what reports a
/// failure and must not fail itself.
fn log(level: LoggerMessageType, message: &str) {
    unsafe {
        sys::bamboo_logger_log(
            level as i32,
            message.as_ptr() as *const c_char,
            message.len(),
        );
        let mut failure = sys::BBString {
            bytes: core::ptr::null(),
            length: 0,
        };
        sys::bamboo_error_take(&mut failure);
        if !failure.bytes.is_null() {
            sys::bamboo_string_release(failure);
        }
    }
}

/// From the first call on, a panic of the library is written to the log of the game — the
/// Output panel of the editor shows it — with the method of the script it happened in and its
/// place in the sources. It is still printed as Rust prints every panic.
fn report_panics() {
    static HOOKED: Once = Once::new();
    HOOKED.call_once(|| {
        // The log of the game is written on the thread the engine calls the scripts on.
        let main = std::thread::current().id();
        let before = std::panic::take_hook();
        std::panic::set_hook(Box::new(move |panic| {
            before(panic);
            if std::thread::current().id() != main {
                return;
            }
            let payload = panic.payload();
            let said = payload
                .downcast_ref::<&str>()
                .copied()
                .or_else(|| payload.downcast_ref::<String>().map(String::as_str))
                .unwrap_or("a panic without words");
            let place = panic
                .location()
                .map(|place| format!(" at {}:{}:{}", place.file(), place.line(), place.column()))
                .unwrap_or_default();
            let message = match RUNNING.get() {
                Some((class, method)) => format!("{class}.{method} panicked{place}: {said}"),
                None => format!("A panic of the scripts{place}: {said}"),
            };
            log(LoggerMessageType::Error, &message);
        }));
    });
}
