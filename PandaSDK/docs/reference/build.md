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

The build of a project is a few lines of CMake, `Scripts/<ProjectName>/CMakeLists.txt`. It is yours:
add libraries there.
