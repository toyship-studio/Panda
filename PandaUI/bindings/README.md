# Bindings of PandaUI for other languages

PandaUI is a C++ library. A program in another language reaches it through one C ABI, and every
language has its own module over that ABI:

```
headers of PandaUI + rules.json
        │  api/extract.py (Clang reads the headers)
        ▼
PandaUI.api.json — the description of the API
        ├─ c/generate.py ─────► CPandaUI.h + CPandaUI.cpp ─► the library CPandaUI (the C ABI)
        ├─ swift/generate.py ─► PandaUI.swift ─► the Swift module PandaUI   (import PandaUI)
        └─ <language>/generate.py ─► …
```

The description is the only thing a generator reads: no generator reads a header, another
generator's output or another generator's code. The three programs here share no code and need
nothing but the Python standard library; only `extract.py` needs Clang.

Nothing of this folder is read, looked for or run unless a build asks for it.

## Building

`PANDAUI_BINDINGS` (empty by default) lists what is built:

| `-DPANDAUI_BINDINGS=` | What the build makes | What it needs |
| --- | --- | --- |
| *(empty)* | PandaUI, as ever | a C++ compiler |
| `c` | the description of the API and the library `CPandaUI` | Python 3.8+, a Clang |
| `swift` | the above, the Swift sources of the module `PandaUI` and the module itself | Swift 6 (`swiftc`) |

A language stands on the C ABI, so naming one brings `c` with it.

```sh
cmake -S PandaUI -B build -DPANDAUI_BINDINGS=c       # the C ABI alone
cmake -S PandaUI -B build -DPANDAUI_BINDINGS=swift   # with the Swift module
cmake --build build
```

| Target | What it is |
| --- | --- |
| `PandaUIApiDescription` | writes `<build>/bindings/PandaUI.api.json` |
| `CPandaUI` | the C ABI: `<build>/bindings/c/generated/include/CPandaUI/CPandaUI.h` and `module.modulemap`, the adapter `generated/CPandaUI.cpp`, the library; links `PandaUI` |
| `PandaUISwiftSources` | writes `<build>/bindings/swift/generated/PandaUI.swift`; its property `PANDAUI_SWIFT_SOURCES` lists the sources of the module (that file and `swift/Sources/*.swift`) |
| `PandaUISwift` | the module `PandaUI` built by `swiftc`, linked by naming the target |
| `PandaUIHelloSwift` | the example: `examples/hello-swift` (built with the backends) |

Options:

- `PANDAUI_BINDINGS_CLANG` — the Clang that reads the headers (`clang++` of the machine unless
  named). It reads them for itself: the compiler of the build may be any, and the description
  is the same text whichever Clang, standard library and platform it was made with.
- `PANDAUI_API_DESCRIPTION=<file>` — a ready description, taken as it is: nothing reads the
  headers and no Clang is asked for.
- `PANDAUI_BINDINGS_SHARED=ON` — `CPandaUI` as a shared library with PandaUI inside it, for a
  language that loads a library at run time. A language that links (Swift) takes the static
  library, as the program has one copy of PandaUI then.
- `PANDAUI_SWIFT_MODULE=OFF` — the Swift sources only, for a project that compiles Swift with a
  target of its own (below).

`CPandaUI` carries what a package of the library takes, as properties of the target:
`PANDAUI_API_DESCRIPTION_FILE`, `CPANDAUI_HEADER`, `CPANDAUI_MODULEMAP`, `CPANDAUI_HOST_HEADER`,
`CPANDAUI_MODULE_DIRECTORY`.

## The description of the API

`PandaUI.api.json` names the types, the properties and the calls of the library, the symbol and
the signature each has in C, who owns what crosses the border and how long a callback lives. It
is the same bytes for the same headers and rules: no path of the machine, no date, the order of
the headers and of their declarations.

| Key | What it holds |
| --- | --- |
| `format` | the version of this file's own shape (1). A generator refuses a format it does not read. |
| `abi.version` | the version of the conventions of the C ABI (below): how a reference, a string, a callback and an error cross. It does not count the functions. |
| `abi.signature` | a SHA-256 over everything a caller is compiled against: the functions with their signatures, the layout of the structures, the values of the enums, the callbacks, the error codes. Two descriptions with one signature are one ABI. |
| `abi.prefix`, `typePrefix`, `module`, `header` | `pandaui`, `PU`, `CPandaUI`, `CPandaUI/CPandaUI.h` |
| `runtime` | what every such library has: the string a call returns, the error codes, `pandaui_abi_version`, `pandaui_api_signature`, `pandaui_error_take`, `pandaui_string_release` |
| `enums` | name, C name, underlying type, `flags` (joined with `\|`), `open` (a number that is no case is a value too), the cases with their values |
| `structs` | plain structures: the fields with their types, the function that gives the default value |
| `callbacks` | the C type, the parameters, `lifetime`: `retained` (the library keeps it) or `scoped` (called before the call returns) |
| `classes` | `kind`: `object` (held by reference, has a `base`) or `value` (copied). `lifetime` names the functions that retain, release, copy. `constructors`, `constants`, `properties` (a getter and, unless read-only, a setter), `methods` |
| `functions` | the free functions |
| `excluded` | every member the rules leave out, with the reason |

An operation — a constructor, a getter, a setter, a method, a function — is described the same
way: its name, `parameters` and `returns` by kind, `cpp` (the name and the parameters of the
declaration), `cName` and `c` (the symbol and its signature in C), `static`, `const`, the
comment of the declaration (`doc`), a default value of a parameter where it is a literal, and
`unavailableIn` — the classes that delete an operation their base class has.

The kinds of a value: `void`, the numbers (`bool`, `int8` … `uint64`, `float32`, `float64`),
`string`, `enum`, `struct`, `object` (with `nullable`), `value`, `callback`.

## What is exported

`api/rules.json` names the headers, the classes held by reference (`objects`), the classes
copied by value (`values`), the free functions and the enums that are open. Of an exported class
**everything public is exported, or the build stops**: each member is

1. carried by the rules for its types — the table below;
2. left out by a general rule: a virtual method and an override (the protocol of a subclass),
   an operator, a template, a copy or a move, a destructor, a nested type, a field of a value
   class, a static datum that is not a constant of its own class, what the compiler writes
   implicitly;
3. or named in `exclude` of the rules, with a reason — the description lists it.

A member that is none of the three stops the extraction with the place, the name and the reason:

```
PandaUI/Elements/Label.hpp:69: PandaUI::Label::setList(std::vector<std::pair<int, float>>): the parameter 'list': 'std::vector<std::pair<int, float>>' is a std::vector: there is no rule for it
extract.py: 1 member(s) of the exported API have no rule. Give its type a rule (bindings/api/extract.py) or leave the member out in the rules, with the reason.
```

So does an exclusion that names no member: a line of the rules does not outlive what it was for.
A new method of an exported class reaches every language by a rebuild, with no wrapper written
by hand, as long as its types have rules.

| In C++ | In the description | In C |
| --- | --- | --- |
| `bool`, `int`, `float`, `size_t`, the fixed-width numbers | a number | the fixed-width type |
| `std::string`, `std::string_view`, by value or `const &` | `string` | in: `const char *` and `size_t <name>_length`; out: `PUString` |
| an enum; one with `operator\|` is a set | `enum` | a typedef of its underlying type and a macro per case |
| a structure of public numbers, enums and such structures | `struct` | a structure, and `pandaui_<struct>_default()` |
| `std::shared_ptr<T>`, `T &`, `T *` of a class of `objects` | `object` | `PU<T> *`; `T *` may be null |
| a class of `values`, by value or `const &` | `value` | `PU<T> *` the caller owns, `const PU<T> *` as an argument |
| `std::function<void(…)>` by value | a `retained` callback | `{context, invoke, release}` |
| `const std::function<void(…)> &` | a `scoped` callback | `{context, invoke}` |
| a static constant of a value class, of its own type | a constant | a function that returns a copy |
| `setX(T)` with `getX()`, `isX()` or `x()` of the same type | a property | two functions |
| a method deleted in a subclass | `unavailableIn` | an error of the call |

What has no rule yet, and is left out in the rules for that reason: a part of an object handed
out by reference (`View::layout()`, `View::surface()`), a list of objects (`getSubviews()`), a
structure that holds a value of a class (the appearance structures), a pointer to a member.
Virtual methods are not exported, so a view is not subclassed with its drawing or its events in
another language: an interface there is made of the views of the library.

## The C ABI

`CPandaUI/CPandaUI.h` is C99 and says the conventions at its top; `abi.version` counts them.

- **Objects.** An object is held through a reference (`PUView *`): one owner of the object. A
  reference a function returns belongs to the caller, who releases it once
  (`pandaui_view_release`). A reference passed to a function or to a callback is lent for the
  call; what keeps the object takes its own (`pandaui_view_retain`). A reference to a class is a
  reference to its base classes (`pandaui_button_as_view`); passed as a class the object is not,
  it is an error of the call. `pandaui_view_class_name` and `pandaui_view_identity` say what the
  object is and whether two references are one object.
- **Values.** A value of a class (`PUAnimation *`) is a copy the caller owns, released by the
  function of its type; passed to a function it stays the caller's.
- **Strings** are UTF-8. In: the bytes and their count, no terminating zero needed. Out: a
  `PUString` the caller releases (`pandaui_string_release`).
- **Callbacks.** A function with a context. One the library keeps has `release`, called exactly
  once when the library lets the callback go — replaced, removed, or with the object that held
  it, whether `invoke` was ever called or not, and also when the call that passed it failed. A
  callback without `release` is called before the function returns, or not at all. A null
  `invoke` is no callback.
- **Errors.** No exception leaves a function. A call that fails does nothing more and returns
  zero — no object, an empty string, a zeroed structure — and the first failure of a thread is
  kept until `pandaui_error_take` reads it: the code (`PU_ERROR_NULL_ARGUMENT`,
  `PU_ERROR_INVALID_ARGUMENT`, `PU_ERROR_UNAVAILABLE`, `PU_ERROR_FAILED`) and a message.
- **Threads.** Everything is called on the thread that runs the interface.
- **Versions.** `pandaui_abi_version()` and `pandaui_api_signature()` answer for the library; the
  macros of the header for what the caller was compiled against. A module compares them once.

Names: `pandaui_<class>_<member>` in snake case, `_create` for a constructor; of the overloads
of a name the first declared keeps the plain symbol and the others say their parameters
(`pandaui_view_set_scale`, `pandaui_view_set_scale_x_y`), so an overload added later renames
nothing. Types are `PU<Name>`, the cases of an enum `PU_<ENUM>_<CASE>`.

A client that loads the shared library, in Python:

```python
library = ctypes.CDLL("libCPandaUI.dylib")
label = library.pandaui_label_create()
text = "Привет".encode("utf-8")
library.pandaui_label_set_text(label, text, len(text))
library.pandaui_view_release(label)
```

### The host

The host of an interface is the code that owns the window: it chooses the window and sets the
root view. It is C++ and links the same copy of PandaUI as the adapter. `CPandaUI/Host.hpp` turns
a reference into the view of the library and back — the same object, its owners kept:

```cpp
#include <CPandaUI/Host.hpp>

PUView *root = makeScreen();               // a function of the other language
window.setRootView(CPandaUI::view(root));  // PandaUI::Window, or Context::setRootView
pandaui_view_release(root);                // the window holds the view now

PUView *again = CPandaUI::reference(window.context().getRootView());  // and the other way
```

## Swift

`import PandaUI` — one generated source (`PandaUI.swift`) and the sources of `swift/Sources`:
`Runtime.swift`, which the generated code stands on, and `Conveniences.swift`, the few
initializers only Swift has. The module imports the C module `CPandaUI` and nothing else — no
Foundation.

- The whole API is `@MainActor`. A class of the library is a `public class` with the same base
  class; a Swift object is one reference to the object of the library and releases it when it
  goes (`isolated deinit`). Two Swift objects may stand for one view: compare with
  `isSame(as:)`. A view the library hands back comes as an object of its real class.
- The library keeps the closures. A handler set on a button lives while the button has it; what
  the closure captured is released when the library lets it go. `animate` makes the changes at
  once; its completion is called later, or released without a call when the window is closed
  first.
- Names: `getRotation`/`setRotation` are the property `rotation`, `isHidden`/`setHidden` the
  property `isHidden`; a method keeps its name. The first argument has no label when it is a view
  or the only thing passed besides closures (`addSubview(view)`, `animate(animation) { … }`), a
  constructor and a static function name every argument. A default value that is a literal is
  carried. An integer is `Int`. An enum is an `enum`, a set an `OptionSet`, an open enum a
  structure with a raw value. An operation a class does not have is `@available(*, unavailable)`.
- A failure of a call is a mistake of the program: it stops with the message of the library.
- The module checks once that the library it is linked with was made from the description its
  sources were made from, and stops with both signatures when it was not.

```swift
import PandaUI

@MainActor
public func makeScreen() -> View {
    let label = Label(text: "Hello")
    let button = Button(text: "Turn") { _ in
        animate(.easeInOut(duration: 0.6)) {
            label.rotation += 90
        } completion: {
            label.text = "Turned"
        }
    }
    return StackView(axis: .vertical, spacing: 24, subviews: [label, button])
}
```

The host takes the root from a C function. `@_spi(Host) import PandaUI` gives the reference of
an object (`handle`, `retainedHandle()`) and makes an object of a reference
(`View.taking(_:)`, `init(owning:)`):

```swift
@_spi(Host) import PandaUI

@_cdecl("make_screen")
public func makeScreenForTheHost() -> OpaquePointer {
    let reference = MainActor.assumeIsolated { UInt(bitPattern: makeScreen().retainedHandle()) }
    return OpaquePointer(bitPattern: reference)!
}
```

### Building Swift

`swift/PandaUISwift.cmake` compiles Swift by `swiftc` in custom commands, so the generator of the
build does not have to know the language (Unix Makefiles do not):

```cmake
include("${PandaUI_SOURCE_DIR}/bindings/swift/PandaUISwift.cmake")
pandaui_add_swift_library(Screens
    SOURCES Screen.swift
    ROOT_VIEWS make_screen=makeScreen     # writes the C function above
)
add_executable(App Host.cpp)
target_link_libraries(App PRIVATE Screens PandaUIGlfwOpenGL)
```

That build of the module is set up for macOS, one architecture. Elsewhere, and wherever a
project has a Swift target of its own, the project compiles the sources:
`-DPANDAUI_BINDINGS=swift -DPANDAUI_SWIFT_MODULE=OFF` asks for no `swiftc`, and

```cmake
get_target_property(sources PandaUISwiftSources PANDAUI_SWIFT_SOURCES)
get_target_property(module_directory CPandaUI CPANDAUI_MODULE_DIRECTORY)
add_library(PandaUIModule STATIC ${sources})                       # LANGUAGES … Swift
set_target_properties(PandaUIModule PROPERTIES Swift_MODULE_NAME PandaUI)
add_dependencies(PandaUIModule PandaUISwiftSources)
target_compile_options(PandaUIModule PRIVATE -swift-version 6)
target_include_directories(PandaUIModule PUBLIC "${module_directory}")
target_link_libraries(PandaUIModule PUBLIC CPandaUI)
```

A package of the library carries the description, `CPandaUI.h`, `module.modulemap`, `Host.hpp`
and the Swift sources rather than a compiled module: a compiled Swift module is of one compiler
version, its sources of any. The sources type-check against the header alone
(`swiftc -typecheck -I <folder of module.modulemap> …`), with no library linked.

`examples/hello-swift` is the whole of it: `Screen.swift` — one file with `import PandaUI`, a
label and a button whose press changes the text and turns the label with an animation — and
`Host.cpp`, which shows it in a window of GLFW and OpenGL.

## Adding a language

1. A folder `bindings/<language>` with its generator — a program that takes
   `--description PandaUI.api.json` and writes the sources of the module — and a `CMakeLists.txt`
   that runs it and builds or exposes the result.
2. `-DPANDAUI_BINDINGS=<language>`.

Nothing else changes: not `extract.py`, not the generator of C, not the generator of another
language, not the CMake file of this folder. A generator is run by hand the same way:

```sh
python3 bindings/swift/generate.py --description PandaUI.api.json --output out/PandaUI.swift
```

A type the description cannot say yet is a rule added to `extract.py`, a line of the adapter in
`c/generate.py`, and then a line in each generator that wants it — a generator stops with the
name of what it does not know rather than skip it.

## Checks

```sh
python3 bindings/check.py [--work <folder>] [--only <check>…]
```

builds the library in its modes in a folder of its own and holds what no window shows: the
default build asks for no tool of the bindings; the build of the C ABI alone and the build with
Swift make the same description, header and functions, and those are the functions the
description names; the description is the same bytes made again; the header is C99, C11 and
C++; a client in Python writes and reads a text in Cyrillic and gets errors for misuse; the
generator of Swift runs alone on a saved description; a property added to a header reaches
Swift by a rebuild; a signature without a rule stops the build with its name and the reason; the
screen of the example is pressed, turns and completes, and a window closed in the middle of a
turn releases its handlers. What compiles Swift runs on a Mac with `swiftc` and is reported as
skipped elsewhere.
