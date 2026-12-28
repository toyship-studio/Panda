cmake_minimum_required(VERSION 3.22)
project(Scripts)

# The scripts of the project: the library the editor loads, and a part of the exported game.
find_package(PandaSDK CONFIG REQUIRED)
panda_add_scripts(Scripts)

# C and C++: a library the scripts use is added here, target_link_libraries(Scripts PRIVATE <library>).
# Swift, Rust and Zig: in Package.swift, Cargo.toml or build.zig; here only a library of the system
# that a package needs.
