//! The module `panda` of a game written in Zig (PandaSDK docs/reference/languages/zig.md).
//!
//! A script is a structure. It has the entity it is on, `entity: panda.Entity`; what it
//! publishes — the fields the inspector shows and a world keeps — is named in `fields`; its
//! methods are the functions the engine calls:
//!
//!     const panda = @import("panda");
//!     const MoveScript = @This();
//!
//!     entity: panda.Entity = 0,
//!     speed: f32 = 0,
//!
//!     pub const fields = .{ .speed = panda.float };
//!
//!     pub fn update(self: *MoveScript, delta_time: f32) void { ... }
//!
//! The game API and the interface are the C form of them, as Zig reads the headers: `panda.c`.
//! Two functions make that form shorter to write: `panda.call` gives a text or a list as one
//! value where the header takes a pointer and a count, and `panda.as` gives a reference to an
//! object as a reference to a class it is derived from — or, asked of a reference to the class
//! everything is derived from, as one to a derived class when the object is of it.

const std = @import("std");

/// CBamboo/CBamboo.h, CBamboo/Scripts.h and CPandaUI/CPandaUI.h, translated by the build.
pub const c = @import("c");

/// The entity a script is on, and every other entity: a number the engine gives.
pub const Entity = c.BBEntityHandle;

/// What a published field is: the kind of one value, and whether it is a list of them.
pub const Field = struct {
    type: c.BBScriptFieldType,
    list: bool = false,
    /// Of an asset of a kind a module brings: the name of the kind ("audio").
    kind: ?[*:0]const u8 = null,
};

/// An `i32`.
pub const integer: Field = .{ .type = c.BB_SCRIPT_FIELD_INTEGER };
/// An `f32`.
pub const float: Field = .{ .type = c.BB_SCRIPT_FIELD_FLOAT };
/// An entity of the world: `panda.Entity`.
pub const entity: Field = .{ .type = c.BB_SCRIPT_FIELD_ENTITY };
/// The handle of an asset of the project: `c.BBTextureHandle` and the like.
pub const texture: Field = .{ .type = c.BB_SCRIPT_FIELD_TEXTURE };
pub const material: Field = .{ .type = c.BB_SCRIPT_FIELD_MATERIAL };
pub const world: Field = .{ .type = c.BB_SCRIPT_FIELD_WORLD };
pub const font: Field = .{ .type = c.BB_SCRIPT_FIELD_FONT };
pub const mesh: Field = .{ .type = c.BB_SCRIPT_FIELD_MESH };

/// The handle of an asset of a kind a module brings: `panda.asset("audio")`.
pub fn asset(comptime kind: [:0]const u8) Field {
    return .{ .type = c.BB_SCRIPT_FIELD_ASSET, .kind = kind.ptr };
}

/// Any number of values, in their order: `panda.list(panda.entity)`. The member is a slice,
/// `[]const panda.Entity`; the engine fills it before `start`, and its memory is the engine's.
pub fn list(comptime of: Field) Field {
    return .{ .type = of.type, .list = true, .kind = of.kind };
}

/// The script of a class on an entity, and null when the entity has none — what
/// `EntityAPI::getScript<T>` is in C++:
///
///     if (panda.getScript(Coin, sensor)) |coin| coin.take();
///
/// The script ends with its entity: ask again rather than keep the pointer.
pub fn getScript(comptime Script: type, on: Entity) ?*Script {
    var index: usize = 0;
    // The scripts of a project are of this module: each begins with what tells its class.
    while (c.bamboo_script_at(on, index)) |self| : (index += 1) {
        const instance: *const Instance = @ptrCast(@alignCast(self));
        if (instance.class == classOf(Script)) return @ptrCast(@alignCast(instance.script));
    }
    return null;
}

/// What the engine holds for an entity that has a script begins with (library.zig of the SDK
/// makes it): what tells the class of the script, and the script.
pub const Instance = struct {
    class: *const anyopaque,
    script: *anyopaque,
};

/// An address that is one for a type: what tells the scripts of a class from all others.
pub fn classOf(comptime Script: type) *const anyopaque {
    return &struct {
        // The structure names the type, and so is another one for every type.
        const of = Script;
        var mark: u8 = 0;
    }.mark;
}

/// Calls a function of the headers with a text or a list given as one value. Where the header
/// takes a pointer and a count — the bytes of a text and how many they are, the items of a
/// list and how many — a slice, a string literal or a pointer to an array gives both:
///
///     panda.call(c.pandaui_label_set_text, .{ label, "Coins: 0" });
///     const coin = panda.call(c.bamboo_world_api_find_by_tag, .{name});
///
/// Everything else is given as the function takes it, a structure written in place too:
/// `.{ .x = 1 }` for a point, `.{ .context = self, .invoke = clicked }` for a callback.
pub fn call(comptime function: anytype, arguments: anytype) Returned(@TypeOf(function)) {
    const Function = @TypeOf(function);
    const parameters = @typeInfo(Function).@"fn".param_types;
    // How many are given is compared before any of them is placed: one too few or too many
    // puts every value after it against the wrong parameter, and that is what would be said.
    comptime {
        var taken: usize = 0;
        for (@typeInfo(@TypeOf(arguments)).@"struct".field_types) |Argument| {
            taken += if (isTwo(parameters, taken, Argument)) 2 else 1;
        }
        if (taken != parameters.len) {
            @compileError("panda.call: " ++ (if (taken < parameters.len) "fewer" else "more") ++ " arguments than `" ++ @typeName(Function) ++ "` takes");
        }
    }
    var given: std.meta.ArgsTuple(Function) = undefined;
    comptime var at: usize = 0;
    inline for (arguments) |argument| {
        if (comptime isTwo(parameters, at, @TypeOf(argument))) {
            given[at] = if (@typeInfo(@TypeOf(argument)).pointer.size == .slice) argument.ptr else argument;
            given[at + 1] = argument.len;
            at += 2;
        } else {
            given[at] = written(@TypeOf(given[at]), argument);
            at += 1;
        }
    }
    return @call(.auto, function, given);
}

/// Whether a value stands for two parameters, a pointer and the count after it.
fn isTwo(comptime parameters: []const ?type, comptime at: usize, comptime Argument: type) bool {
    return at + 1 < parameters.len and parameters[at + 1] == usize and isRun(Argument);
}

fn Returned(comptime Function: type) type {
    return switch (@typeInfo(Function)) {
        .@"fn" => |function| function.return_type orelse void,
        else => @compileError("panda.call takes a function of the headers, and this is `" ++ @typeName(Function) ++ "`"),
    };
}

/// Whether a value is a run of items that knows its length: a slice, or a pointer to an array
/// (which a string literal is).
fn isRun(comptime Value: type) bool {
    return switch (@typeInfo(Value)) {
        .pointer => |pointer| pointer.size == .slice or (pointer.size == .one and @typeInfo(pointer.child) == .array),
        else => false,
    };
}

/// A value as the type a function takes. A structure written in place — `.{ .x = 1 }` among
/// the arguments of `call`, where no type stands before it — is the structure of the header
/// with the members that were written, and zeros for the rest, as the header's own are.
fn written(comptime Target: type, value: anytype) Target {
    const Value = @TypeOf(value);
    if (Value == Target or @typeInfo(Value) != .@"struct" or @typeInfo(Target) != .@"struct") return value;
    const literal = @typeInfo(Value).@"struct";
    // A structure of the headers is `extern`: one of another type is a mistake to say.
    if (literal.layout != .auto or (literal.is_tuple and literal.field_names.len > 0)) return value;
    var result: Target = .{};
    inline for (literal.field_names) |name| {
        if (!@hasField(Target, name)) @compileError("`" ++ @typeName(Target) ++ "` has no member `" ++ name ++ "`");
        @field(result, name) = written(@FieldType(Target, name), @field(value, name));
    }
    return result;
}

/// A reference to an object of the interface as a reference to another of its classes. To a
/// class it is derived from, `panda.as(c.PUView, button)`: every button is a view. And, asked
/// of a reference to the class everything is derived from, to one of the classes derived from
/// it, `panda.as(c.PULabel, view)`: null when the view is no label — the way to find out what
/// a view the library handed back is. The header has a function for each of the two
/// (`c.pandaui_button_as_view`, `c.pandaui_view_as_label`), and this finds it by the two types —
/// what the macro `pandaui_as_view` of the header does in C for the first. Two classes the
/// header has no function for do not compile.
pub fn as(comptime Base: type, object: anytype) ?*Base {
    const Class = comptime switch (@typeInfo(@TypeOf(object))) {
        .optional => |optional| switch (@typeInfo(optional.child)) {
            .pointer => |pointer| pointer.child,
            else => @compileError("panda.as takes a reference to an object of the interface, and this is `" ++ @typeName(@TypeOf(object)) ++ "`"),
        },
        .pointer => |pointer| pointer.child,
        else => @compileError("panda.as takes a reference to an object of the interface, and this is `" ++ @typeName(@TypeOf(object)) ++ "`"),
    };
    if (Class == Base) return object;
    if (@typeInfo(Class) != .@"opaque") {
        @compileError("panda.as takes a reference to an object of the interface, and this is `" ++ @typeName(@TypeOf(object)) ++ "`");
    }
    // The functions of a class stand in its type, as Zig reads the header: the one that takes
    // the class and returns the other is the one. It is told by its type first, which is one
    // comparison, and by its name among the few that are left: the class everything is derived
    // from has hundreds of functions, and a step of the search for each is no runaway loop.
    const function = comptime found: {
        const names = @typeInfo(Class).@"opaque".decl_names;
        @setEvalBranchQuota(2000 + 2 * names.len);
        for (names) |name| {
            if (@TypeOf(@field(Class, name)) != fn (?*Class) callconv(.c) ?*Base) continue;
            if (std.mem.find(u8, name, "_as_") != null) break :found name;
        }
        @compileError("the header has no function that makes a `" ++ @typeName(Class) ++ "` a `" ++ @typeName(Base) ++
            "`: a class is derived from the other, or the other is asked of a reference to the class everything is derived from");
    };
    return @field(Class, function)(object);
}
