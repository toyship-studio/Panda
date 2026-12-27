# Languages

A project is written in one language. It is chosen in **New Project** and kept as `"language"` in
[`project.json`](../project.md).

| | A script is | Its fields | It needs |
|---|---|---|---|
| **C++** `cpp` | a class and `REGISTER_SCRIPT` | `PANDA_FIELD(member)` | a C++ compiler |
| [**C**](c.md) `c` | a structure and `PANDA_SCRIPT` | `PANDA_FIELD(member, KIND)` | a C compiler |
| [**Swift**](swift.md) `swift` | a class | `@Field var` | Swift 6.2 |
| [**Rust**](rust.md) `rust` | a structure and `script!` | `script!(Type { members })` | Rust 1.85 |
| [**Zig**](zig.md) `zig` | a file | `pub const fields` | Zig 0.17 |

- Everything about [scripts](../scripts.md), [fields](../fields.md) and the
  [interface](../interface.md) holds in every language. Those pages speak C++; the card of a language
  says how the names change.
- Every language has the whole API and runs on macOS, Windows, Linux and iOS.
- The form of a new project says when a compiler is missing on your machine.

**Only in C++:** `EntityAPI::getScript` (share a state instead), the layout of a collection
(`CollectionViewLayout`), a view that takes typed text (`TextInput`).

The editor offers the languages its SDK was packaged with: the folders of `languages/`. When you build
the engine yourself, `PANDA_SDK_LANGUAGES` names them.
