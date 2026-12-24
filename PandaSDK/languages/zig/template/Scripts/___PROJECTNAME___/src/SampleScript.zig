const std = @import("std");
const panda = @import("panda");
const c = panda.c;
const SampleScript = @This();

// The entity the script is on: written by the engine.
entity: panda.Entity = 0,
value: i32 = 0,

// What the inspector shows and a world keeps.
pub const fields = .{ .value = panda.integer };

pub fn update(self: *SampleScript, delta_time: f32) void {
    _ = delta_time;
    if (c.bamboo_input_is_key_pressed(c.BB_KEY_L)) {
        std.log.info("Hello Panda! value: {d}", .{self.value});
    }
}
