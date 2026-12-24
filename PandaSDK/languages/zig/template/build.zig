//! The build of the scripts of the game. The editor runs it (through
//! Scripts/___PROJECTNAME___/CMakeLists.txt), and so do `zig build` and a Zig language server,
//! which find it here, at the root of the project.
//!
//! Scripts/___PROJECTNAME___/sdk/ is the Zig of the PandaSDK the project is built with, written
//! by the build of the project: build the scripts in the editor once before zig is asked about
//! them.

const std = @import("std");
const sdk = @import("Scripts/___PROJECTNAME___/sdk/panda_build.zig");

pub fn build(b: *std.Build) void {
    // The scripts as a static library: the sources of Scripts/___PROJECTNAME___/src, where
    // root.zig lists them. `game` is the module of those sources: a package the scripts use is
    // added to it, `game.addImport("name", b.dependency("name", .{}).module("name"))`.
    const game = sdk.addScripts(b);
    _ = game;
}
