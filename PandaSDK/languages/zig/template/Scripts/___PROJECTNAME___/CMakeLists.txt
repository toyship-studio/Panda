cmake_minimum_required(VERSION 3.22)
project(___PROJECTNAME___)

# The scripts of the game are Zig: the sources of src/, built by zig (build.zig at the root of the
# project) and linked into the library the editor loads. A structure that `scripts` of
# src/root.zig lists is a script (PandaSDK docs/reference/languages/zig.md).
find_package(PandaSDK CONFIG REQUIRED)
panda_add_scripts(___PROJECTNAME___ LANGUAGE zig)
