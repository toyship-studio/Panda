# Bindings of PandaUI for other languages

A program in another language reaches PandaUI through one C ABI, and each language has a module of its
own over it:

```
headers of PandaUI + api/rules.json
        │  api/extract.py (Clang reads the headers)
        ▼
PandaUI.api.json — the description of the API
        ├─ c/generate.py ─────► CPandaUI.h + CPandaUI.cpp ─► the library CPandaUI (the C ABI)
        ├─ swift/generate.py ─► PandaUI.swift ─► the Swift module PandaUI   (import PandaUI)
        ├─ rust/generate.py ──► generated.rs ──► the Rust crate pandaui     (use pandaui::*)
        └─ <language>/generate.py ─► …
```

| Read | For |
| --- | --- |
| [api/README.md](api/README.md) | what is exported, the rules, the description |
| [c/README.md](c/README.md) | the conventions of the C ABI, a class a caller derives from, the host |
| [swift/README.md](swift/README.md) | how the API reads in Swift, building the module |
| [rust/README.md](rust/README.md) | how it reads in Rust, the crate |

- **A generator reads the description and nothing else**: no header, no output and no code of another
  generator. The programs need only the Python standard library; `extract.py` needs Clang.
- **Nothing of this folder is read, looked for or run unless a build asks for it.**
- **Only the rules name the library.** One that stands on PandaUI makes its own bindings from its own
  rules, with the same CMake functions (`cmake/Bindings.cmake`, `swift/Generate.cmake`,
  `rust/Generate.cmake`). The game API of Panda Engine does (`PandaSDK/bindings`).

## Building

```sh
cmake -S PandaUI -B build -DPANDAUI_BINDINGS=swift
cmake --build build
```

| `PANDAUI_BINDINGS` | What is built | What it needs |
| --- | --- | --- |
| *(empty, the default)* | PandaUI alone | a C++ compiler |
| `c` | the description and the library `CPandaUI` | Python 3.8, Clang 14 |
| `swift` | the same and the Swift module `PandaUI` | Swift 6.2 |
| `rust` | the same as `c` and the crate `pandaui` | cargo (Rust 1.85) to compile it; without cargo it is only written |

| Target | What it makes in `<build>/bindings` |
| --- | --- |
| `PandaUIApiDescription` | `PandaUI.api.json` |
| `CPandaUI` | `c/generated`: the header, the module map, the adapter; and the library |
| `PandaUISwiftSources`, `PandaUISwift` | the Swift sources; the module compiled by `swiftc` |
| `PandaUIRustCrate` | `rust/pandaui`, the crate |
| `PandaUIHelloSwift` | the example, `examples/hello-swift` (built with the backends) |

What a package of the library takes are properties of these targets (`BINDINGS_…`,
`CPANDAUI_HOST_HEADER`).

| Option | What it does |
| --- | --- |
| `PANDAUI_BINDINGS_CLANG` | the Clang that reads the headers. The description is the same text whichever it is |
| `PANDAUI_API_DESCRIPTION=<file>` | takes a ready description: no header is read and no Clang asked for |
| `PANDAUI_BINDINGS_SHARED=ON` | `CPandaUI` as a shared library with PandaUI inside, for a language that loads it at run time. A language that links takes the static one, so the program has one copy of PandaUI |
| `PANDAUI_SWIFT_MODULE=OFF` | the Swift sources without the module |
| `PANDAUI_BINDINGS_TRACE=ON` | a library that says which of its functions a program calls ("Checks") |

## Adding a language

1. A folder `bindings/<language>`: a generator that takes `--description PandaUI.api.json` and writes the
   module, and a `CMakeLists.txt` that runs it. The step is a function of a `Generate.cmake` when a library
   that stands on PandaUI is to use it too.
2. `-DPANDAUI_BINDINGS=<language>`.

Nothing else changes. A language that reads C headers by itself, such as Zig, needs no folder at all.

A type the description cannot say yet is a rule in `extract.py`, a line of the adapter in `c/generate.py`,
then a line in each generator that wants it. A generator stops at what it does not know and names it.

## Checks

```sh
python3 bindings/check.py [--work <folder>] [--only <check>…]
```

It builds the library in its modes and holds what no window shows:

- the default build asks for no tool of the bindings, and every mode makes the same description and header;
- the header is C99, C11 and C++; clients in Python and Rust pass text, get errors for a misuse, make views
  with methods of their own and see everything released once;
- a new property reaches Swift by a rebuild, and a signature without a rule stops the build with its name;
- the screen of the example is pressed, turns and completes.

What needs `swiftc` or cargo is reported as skipped where there is none.

How much of the API a program calls is measured with a library built with the trace: each function writes
its name once into the file the variable names.

```sh
cmake -S PandaUI -B build-trace -DPANDAUI_BINDINGS=c -DPANDAUI_BINDINGS_TRACE=ON
cmake --build build-trace --target CPandaUI
PANDAUI_BINDINGS_TRACE=/tmp/called.txt ./a-program-linked-with-that-library
```
