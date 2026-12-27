cmake_minimum_required(VERSION 3.22)
project(___PROJECTNAME___)

# The scripts of the game are Rust: the crate of this folder (Cargo.toml, src/), built by cargo
# and linked into the library the editor loads. A structure that implements Script is a script
# (PandaSDK docs/reference/languages/rust.md).
find_package(PandaSDK CONFIG REQUIRED)
panda_add_scripts(___PROJECTNAME___ LANGUAGE rust)
