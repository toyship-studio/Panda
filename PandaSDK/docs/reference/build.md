# Building scripts

**Play** builds what has changed. The rest is here.

| Where | How |
|---|---|
| the editor | <kbd>⌘B</kbd> |
| the CMake panel | **Configure**, **Build**, **Clean** (the next build starts from nothing), **Stop** |
| a terminal | `Scripts/<ProjectName>/scripts/configure_scripts.sh debug`, then `build_scripts.sh debug` |

- The editor loads the new library by itself. While the game plays it waits for **Stop**.
- An error in the output is a link to its file and line.
- CMake, the generator and the compilers are found by themselves. To choose your own: **Settings →
  Editor → Toolchain**, or `"toolchain"` in the `settings.json` of the editor (`cmake`, `generator`,
  `cCompiler`, `cxxCompiler`; empty means the default).

## Libraries

A library is added next to the code that uses it, once. It is then in the editor and in the game.

| For | Add it in |
|---|---|
| scripts in C++ or C | `Scripts/<ProjectName>/CMakeLists.txt` |
| scripts in Swift | `Package.swift` |
| scripts in Rust | `Scripts/<ProjectName>/Cargo.toml` |
| scripts in Zig | `build.zig` |
| the entry point of the game | `Export/CMakeLists.txt` |

```cmake
find_package(ZLIB REQUIRED)
target_link_libraries(Scripts PRIVATE ZLIB::ZLIB)
```

- A package of Swift, Rust or Zig may need a library of the system: the build then stops at an undefined
  symbol. Name it in `Scripts/<ProjectName>/CMakeLists.txt`: `target_link_libraries(Scripts PRIVATE z)`.
- A dynamic library of C or C++ is not copied into the game: take a static one, or copy it in
  `Export/CMakeLists.txt`.
