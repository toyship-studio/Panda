//! The root of the script library of a project written in Zig: what the build of the project
//! compiles (panda_build.zig.in of this folder). It tells the engine of the scripts the project
//! lists — `scripts` of its src/root.zig — makes and releases their instances, writes the
//! fields a world holds into them, and sends `std.log` to the log of the game.

const std = @import("std");
const panda = @import("panda");
const game = @import("game");
const c = panda.c;

pub const std_options: std.Options = .{ .logFn = log };

const memory = std.heap.c_allocator;

/// The scripts of the project.
const scripts = if (@hasDecl(game, "scripts"))
    game.scripts
else
    @compileError("src/root.zig lists the scripts of the project: `pub const scripts = .{ @import(\"SampleScript.zig\") };`");

comptime {
    // A world knows a script by its name, so two scripts of one name are a mistake of the
    // project. Every two names are compared letter by letter, and the compiler stops an
    // evaluation that goes on longer than it was told it may: this one grows with the project.
    var letters: usize = 0;
    for (scripts) |Script| letters += @typeName(Script).len;
    @setEvalBranchQuota(@intCast(1000 + 4 * scripts.len * (letters + scripts.len)));
    var names: [scripts.len][]const u8 = undefined;
    for (scripts, &names) |Script, *name| name.* = nameOf(Script);
    for (names, 0..) |name, index| {
        for (names[0..index]) |before| {
            if (std.mem.eql(u8, before, name)) {
                @compileError("two scripts of the project are named " ++ name ++ ": a world knows a script by its name");
            }
        }
    }
}

/// The engine asks the library for its scripts through this (CBamboo/Scripts.h).
export fn pandaRegisterScripts() void {
    inline for (scripts) |Script| {
        register(Script);
    }
}

// ------------------------------------------------------------------ the log

/// `std.log` of the scripts: lines of the Output panel of the editor and of the log of the game.
fn log(comptime level: std.log.Level, comptime scope: @EnumLiteral(), comptime format: []const u8, arguments: anytype) void {
    const kind = switch (level) {
        .err => c.BB_LOGGER_MESSAGE_TYPE_ERROR,
        .warn => c.BB_LOGGER_MESSAGE_TYPE_WARNING,
        .info, .debug => c.BB_LOGGER_MESSAGE_TYPE_INFO,
    };
    const whole = comptime if (scope == .default) format else "(" ++ @tagName(scope) ++ ") " ++ format;
    var room: [1024]u8 = undefined;
    if (std.fmt.bufPrint(&room, whole, arguments)) |line| {
        c.bamboo_logger_log(kind, line.ptr, line.len);
    } else |_| {
        // A longer line gets the memory it needs.
        const line = std.fmt.allocPrint(memory, whole, arguments) catch return;
        defer memory.free(line);
        c.bamboo_logger_log(kind, line.ptr, line.len);
    }
}

// ------------------------------------------------------------------ what a script is

/// A method the engine calls: its name in a script and in BBScriptMethods of the C ABI, and
/// what the engine gives it besides the script.
const Method = struct {
    name: [:0]const u8,
    slot: [:0]const u8,
    argument: ?type = null,
};

const methods = [_]Method{
    .{ .name = "start", .slot = "start" },
    .{ .name = "fixedUpdate", .slot = "fixed_update", .argument = f32 },
    .{ .name = "update", .slot = "update", .argument = f32 },
    .{ .name = "lateUpdate", .slot = "late_update", .argument = f32 },
    .{ .name = "beginCollisionTouch", .slot = "begin_collision_touch", .argument = panda.Entity },
    .{ .name = "endCollisionTouch", .slot = "end_collision_touch", .argument = panda.Entity },
    .{ .name = "beginSensorOverlap", .slot = "begin_sensor_overlap", .argument = panda.Entity },
    .{ .name = "endSensorOverlap", .slot = "end_sensor_overlap", .argument = panda.Entity },
    .{ .name = "onApplicationFocus", .slot = "on_application_focus", .argument = bool },
    .{ .name = "onApplicationPause", .slot = "on_application_pause", .argument = bool },
    .{ .name = "shutdown", .slot = "shutdown" },
};

/// The name of a script as worlds have it: the name of the structure without the path of its
/// declaration (`SampleScript` of the file SampleScript.zig, `Coin` of `pub const Coin = struct`).
fn nameOf(comptime Script: type) [:0]const u8 {
    comptime {
        const whole = @typeName(Script);
        const from = if (std.mem.findScalarLast(u8, whole, '.')) |dot| dot + 1 else 0;
        return whole[from..];
    }
}

/// The names of the published fields, in the order `fields` has them.
fn published(comptime Script: type) []const [:0]const u8 {
    comptime {
        if (!@hasDecl(Script, "fields")) return &.{};
        return @typeInfo(@TypeOf(Script.fields)).@"struct".field_names;
    }
}

fn fieldOf(comptime Script: type, comptime name: []const u8) panda.Field {
    return @field(Script.fields, name);
}

/// Says at compile time what of a script is not as the engine needs it.
fn check(comptime Script: type) void {
    if (@typeInfo(Script) != .@"struct") {
        @compileError("`scripts` of src/root.zig lists structures, and `" ++ @typeName(Script) ++ "` is not one");
    }
    const name = nameOf(Script);
    if (!std.zig.isValidId(name)) {
        @compileError("`" ++ @typeName(Script) ++ "` has no name a world could know the script by: a script is a file or a named structure");
    }
    if (!@hasField(Script, "entity") or @FieldType(Script, "entity") != panda.Entity) {
        @compileError(name ++ " has no `entity: panda.Entity = 0`: the entity a script is on");
    }
    // The engine makes a script with the defaults of its members.
    const members = @typeInfo(Script).@"struct";
    for (members.field_names, members.field_attrs) |member, attributes| {
        if (attributes.default_value_ptr == null) {
            @compileError(name ++ "." ++ member ++ " has no default value: the engine makes a script with the defaults of its members");
        }
    }
    if (@hasDecl(Script, "fields") and (@typeInfo(@TypeOf(Script.fields)) != .@"struct" or @TypeOf(Script.fields) == panda.Field)) {
        @compileError(name ++ ".fields names the published members: `pub const fields = .{ .speed = panda.float };`");
    }
    for (published(Script)) |field| {
        if (!@hasField(Script, field)) {
            @compileError(name ++ ".fields names `" ++ field ++ "`, and the structure has no such member");
        }
        if (@TypeOf(@field(Script.fields, field)) != panda.Field) {
            @compileError(name ++ ".fields." ++ field ++ " is a kind of field: panda.integer, panda.float, panda.entity, " ++
                "panda.texture, panda.material, panda.world, panda.font, panda.mesh, panda.asset(\"kind\"), or panda.list of one");
        }
        const said = fieldOf(Script, field);
        const Member = @FieldType(Script, field);
        const Value = if (said.list) item: {
            const slice = @typeInfo(Member);
            if (slice != .pointer or slice.pointer.size != .slice or !slice.pointer.attrs.@"const") {
                @compileError(name ++ "." ++ field ++ " is published as a list: its type is a slice, `[]const T`");
            }
            break :item slice.pointer.child;
        } else Member;
        const right = switch (said.type) {
            c.BB_SCRIPT_FIELD_INTEGER => Value == i32,
            c.BB_SCRIPT_FIELD_FLOAT => Value == f32,
            else => Value == u32,
        };
        if (!right) {
            @compileError(name ++ "." ++ field ++ ": a published value is an `i32` (panda.integer), an `f32` (panda.float) or " ++
                "a handle (panda.entity, panda.texture, ...), and this one is `" ++ @typeName(Value) ++ "`");
        }
    }
    for (methods) |method| {
        if (!@hasDecl(Script, method.name)) continue;
        const takes: []const ?type = switch (@typeInfo(@TypeOf(@field(Script, method.name)))) {
            .@"fn" => |function| function.param_types,
            else => &.{},
        };
        const given: usize = if (method.argument == null) 1 else 2;
        var right = takes.len == given;
        if (right) {
            const self = takes[0] orelse void;
            right = self == *Script or self == *const Script;
        }
        if (right and given == 2) right = (takes[1] orelse void) == method.argument.?;
        if (!right) {
            @compileError(name ++ "." ++ method.name ++ " is not as the engine calls it: `pub fn " ++ method.name ++ "(self: *" ++ name ++
                (if (method.argument) |Argument| ", value: " ++ @typeName(Argument) else "") ++ ") void`");
        }
    }
}

/// What the engine holds for an entity that has the script: what tells its class (the engine is
/// given the address of that), the structure of the script, and which of its lists hold memory
/// given here.
fn Instance(comptime Script: type) type {
    return struct {
        told: panda.Instance,
        script: Script,
        given: [published(Script).len]bool,
    };
}

fn register(comptime Script: type) void {
    // What is found out of a script at compile time grows with its members and its fields.
    comptime if (@typeInfo(Script) == .@"struct") {
        @setEvalBranchQuota(@intCast(1000 + 100 * @typeInfo(Script).@"struct".field_names.len));
    };
    comptime check(Script);
    const class_name = comptime nameOf(Script);
    const names = comptime published(Script);
    const table = comptime described: {
        var fields: [names.len]c.BBScriptField = undefined;
        for (names, 0..) |name, index| {
            const said = fieldOf(Script, name);
            fields[index] = .{
                .name = name.ptr,
                .type = said.type,
                .list = said.list,
                .kind = if (said.kind) |kind| kind else null,
            };
        }
        const kept = fields;
        break :described kept;
    };
    const Held = Instance(Script);
    const glue = struct {
        fn of(self: ?*anyopaque) *Held {
            const told: *panda.Instance = @ptrCast(@alignCast(self.?));
            return @fieldParentPtr("told", told);
        }

        fn create(_: ?*anyopaque, on: c.BBEntityHandle) callconv(.c) ?*anyopaque {
            const held = memory.create(Held) catch return null;
            held.* = .{ .told = .{ .class = panda.classOf(Script), .script = &held.script }, .script = .{}, .given = @splat(false) };
            held.script.entity = on;
            return &held.told;
        }

        fn destroy(self: ?*anyopaque) callconv(.c) void {
            const held = of(self);
            inline for (names, 0..) |name, index| {
                if (comptime fieldOf(Script, name).list) {
                    if (held.given[index]) memory.free(@field(held.script, name));
                }
            }
            memory.destroy(held);
        }

        // A value of a field crosses as four bytes: an i32, an f32 or the number of a handle.
        fn assign(self: ?*anyopaque, field: u32, values: ?*const anyopaque, count: u32) callconv(.c) void {
            const held = of(self);
            inline for (names, 0..) |name, index| {
                if (field == index) {
                    const Member = @FieldType(Script, name);
                    if (comptime fieldOf(Script, name).list) {
                        const Item = @typeInfo(Member).pointer.child;
                        var items: []Item = &.{};
                        if (values != null and count > 0) {
                            items = memory.alloc(Item, count) catch {
                                std.log.err("{s}: no memory for the {d} items of the field {s}", .{ class_name, count, name });
                                return;
                            };
                            const bytes: [*]const u8 = @ptrCast(values.?);
                            @memcpy(std.mem.sliceAsBytes(items), bytes[0 .. items.len * @sizeOf(Item)]);
                        }
                        if (held.given[index]) memory.free(@field(held.script, name));
                        @field(held.script, name) = items;
                        held.given[index] = items.len > 0;
                    } else if (values != null and count > 0) {
                        const bytes: [*]const u8 = @ptrCast(values.?);
                        @memcpy(std.mem.asBytes(&@field(held.script, name)), bytes[0..@sizeOf(Member)]);
                    }
                    return;
                }
            }
        }

        // A call of the game API or of the interface that fails returns zero and keeps why
        // (bamboo_error_take). A script rarely asks: what a method left behind is said here,
        // once for the call of the method.
        fn report(comptime method: []const u8) void {
            var message: c.BBString = .{};
            if (c.bamboo_error_take(&message) != c.BB_ERROR_NONE) {
                const why: []const u8 = if (message.bytes != null) message.bytes[0..message.length] else "a call of the game API failed";
                std.log.err("{s}.{s}: {s}", .{ class_name, method, why });
            }
            c.bamboo_string_release(message);
            var text: c.PUString = .{};
            if (c.pandaui_error_take(&text) != c.PU_ERROR_NONE) {
                const why: []const u8 = if (text.bytes != null) text.bytes[0..text.length] else "a call of the interface failed";
                std.log.err("{s}.{s}: {s}", .{ class_name, method, why });
            }
            c.pandaui_string_release(text);
        }

        // A method of the script, called with what the engine gives. An error it returns is
        // said in the log.
        fn call(comptime method: []const u8, self: ?*anyopaque, arguments: anytype) void {
            const result = @call(.auto, @field(Script, method), .{&of(self).script} ++ arguments);
            if (@typeInfo(@TypeOf(result)) == .error_union) {
                result catch |problem| std.log.err("{s}.{s}: {s}", .{ class_name, method, @errorName(problem) });
            }
            report(method);
        }
    };
    // The engine is given a method only where the script has it.
    var entries: c.BBScriptMethods = .{};
    inline for (methods) |method| {
        if (@hasDecl(Script, method.name)) {
            @field(entries, method.slot) = if (method.argument) |Argument| &struct {
                fn entry(self: ?*anyopaque, value: Argument) callconv(.c) void {
                    glue.call(method.name, self, .{value});
                }
            }.entry else &struct {
                fn entry(self: ?*anyopaque) callconv(.c) void {
                    glue.call(method.name, self, .{});
                }
            }.entry;
        }
    }
    const class: c.BBScriptClass = .{
        .name = class_name.ptr,
        .order = if (@hasDecl(Script, "order")) Script.order else 0,
        .fields = if (table.len > 0) &table else null,
        .field_count = table.len,
        .context = null,
        .create = &glue.create,
        .destroy = &glue.destroy,
        .assign = &glue.assign,
        .methods = entries,
    };
    c.bamboo_script_class_register(&class);
    glue.report("register");
}
