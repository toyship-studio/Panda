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
        ├─ rust/generate.py ──► generated.rs ──► the Rust crate pandaui     (use pandaui::*)
        └─ <language>/generate.py ─► …
```

The description is the only thing a generator reads: no generator reads a header, another
generator's output or another generator's code. The programs here share no code and need
nothing but the Python standard library; only `extract.py` needs Clang.

Nothing of this folder is read, looked for or run unless a build asks for it.

The mechanism is not PandaUI's alone. Nothing in the extraction or in a generator names the
library: the rules do (`library`, `namespace`, the prefixes of the C ABI), and the steps are
CMake functions (`cmake/Bindings.cmake`, `swift/Generate.cmake`, `rust/Generate.cmake`). A
library that stands on PandaUI makes its own bindings with them from its own rules — the game
API of Panda Engine does (`PandaSDK/bindings`; `context/bindings.md` of the engine).

## Building

`PANDAUI_BINDINGS` (empty by default) lists what is built:

| `-DPANDAUI_BINDINGS=` | What the build makes | What it needs |
| --- | --- | --- |
| *(empty)* | PandaUI, as ever | a C++ compiler |
| `c` | the description of the API and the library `CPandaUI` | Python 3.8+, Clang 14 or newer |
| `swift` | the above, the Swift sources of the module `PandaUI` and the module itself | Swift 6.2 or newer (`swiftc`) |
| `rust` | the above and the Rust crate `pandaui`, compiled where cargo is found | nothing more; cargo (Rust 1.85) to compile it |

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
| `PandaUISwiftSources` | writes `<build>/bindings/swift/generated/PandaUI.swift` and `Runtime.swift`; its property `BINDINGS_SWIFT_SOURCES` lists the sources of the module (those and `swift/Sources/*.swift`) |
| `PandaUISwift` | the module `PandaUI` built by `swiftc`, linked by naming the target |
| `PandaUIRustCrate` | puts the crate together in `<build>/bindings/rust/pandaui` (`Cargo.toml`, `src/lib.rs` of `rust/crate`, the written `src/generated.rs` and `src/runtime.rs`) and runs `cargo check` on it where cargo is found; its properties `BINDINGS_RUST_CRATE`, `BINDINGS_RUST_MANIFEST`, `BINDINGS_RUST_SOURCES` name the folder and its files |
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
- `PANDAUI_BINDINGS_TRACE=ON` — the libraries of the C ABI say which of their functions a
  program calls: a function writes its name, the first time it is called, as a line of the file
  the environment variable `PANDAUI_BINDINGS_TRACE` names where the program runs, and nothing
  without the variable. It is how the share of the API a program of a language reaches is
  measured (Checks). A library built without the option has nothing of it.

`CPandaUI` carries what a package of the library takes, as properties of the target:
`BINDINGS_DESCRIPTION_FILE`, `BINDINGS_MODULE_DIRECTORY` (the folder of the header and of the
module map), `BINDINGS_MODULE_FILES` (the files in it) and `CPANDAUI_HOST_HEADER`.

## The description of the API

`PandaUI.api.json` names the types, the properties and the calls of the library, the symbol and
the signature each has in C, who owns what crosses the border and how long a callback lives. It
is the same bytes for the same headers and rules: no path of the machine, no date, the order of
the headers and of their declarations.

| Key | What it holds |
| --- | --- |
| `format` | the version of this file's own shape (5). A generator refuses a format it does not read. |
| `library`, `namespace`, `headers` | the library as the rules name it (`PandaUI`), its C++ namespace and the headers that were read |
| `abi.version` | the version of the conventions of the C ABI (below): how a reference, a handle, a string, a list, a callback and an error cross. It does not count the functions. |
| `abi.signature` | a SHA-256 over everything a caller is compiled against: the functions with their signatures, the layout of the structures, the values of the enums, the callbacks, the error codes. Two descriptions with one signature are one ABI. |
| `abi.prefix`, `typePrefix`, `module`, `header` | `pandaui`, `PU`, `CPandaUI`, `CPandaUI/CPandaUI.h` |
| `runtime` | what every such library has: the string and the list a call returns, the error codes, `pandaui_abi_version`, `pandaui_api_signature`, `pandaui_error_take`, `pandaui_string_release`, `pandaui_list_release` |
| `enums` | name, C name, underlying type, `flags` (joined with `\|`), `open` (a number that is no case is a value too), the cases with their values |
| `handles` | the types that are a number naming a thing the library keeps (`EntityHandle`): the underlying number, `constructible` (a caller may make one of a number), the text constants of the type |
| `structs` | plain structures: the fields with their types and their other names (`aliases`), the function that gives the default value |
| `lists` | the lists a call returns: the C type and what an item is |
| `callbacks` | the C type, the parameters, `lifetime`: `retained` (the library keeps it) or `scoped` (called before the call returns) |
| `protocols` | a class the code of a caller derives from (`View`, `Script`): its virtual methods as a table of functions in C (`cName`), each taking the caller's object as `self`. A method the class does not have itself is `pure`: the table has to have it. Where the class is one of `objects` too, the library makes its objects with a table: `class`; `object`, the name a method is given the object by; `create`, `begin` and `self`, the functions that make an object with a table, lay the table over the next object of a class derived from it, and give back the `self` an object was made with; `peer`, the functions of an object the caller's object owns; and of a method `class`, the one of the hierarchy that declares it, and `base`, the function that calls it as the class itself has it |
| `classes` | `kind`: `object` (held by reference, has a `base`), `value` (copied), `part` (of the object `owner`, reached by its `accessor`) or `borrowed` (lent). `lifetime` names the functions that retain, release, copy. `cast` of an object that has a base class: the function that asks a reference to the class everything is derived from (`from`) for a reference to this one. `constructors`, `constants`, `properties` (a getter and, unless read-only, a setter), `methods` |
| `namespaces` | a namespace of functions (`WorldAPI`): its name, the part of the C symbols it gives (`cPrefix`) and its functions |
| `functions` | the free functions |
| `names` | by language, what the rules call a member there (below, "The names of a language") |
| `excluded` | every member the rules leave out, with the reason |

An operation — a constructor, a getter, a setter, a method, a function — is described the same
way: its name, `parameters` and `returns` by kind, `cpp` (the name and the parameters of the
declaration), `cName` and `c` (the symbol and its signature in C), `static`, `const`, the
comment of the declaration (`doc`), a default value of a parameter where it is a literal or the
empty value of its type (`{}`, `T()`, `nullptr`: `empty`),
`access: inout` of a parameter the function writes to, and `access: protected` under `cpp` for
what a class keeps for the classes derived from it: an operation of an object made with a table
of its methods, and an error of the call for any other.

The kinds of a value: `void`, the numbers (`bool`, `int8` … `uint64`, `float32`, `float64`),
`string`, `enum`, `struct`, `handle`, `list` (with what an item is), `object` (with
`nullable`), `value`, `callback`.

## What is exported

Everything public of the library, or the build stops. `api/rules.json` says what each thing is
and what is left out, and nothing is exported or dropped because the rules forgot to name it:

- **Every header** of the include directories of the library is listed in `headers` or left out
  in `exclude`.
- **Every type** an exported header declares where a caller reaches it is exported: named in the
  rules, found by its use, or taken for what it is — an enum, a plain structure, a value of
  fields, a class of static functions (a namespace).
- **Every public member** of an exported class, and every function and constant of an exported
  namespace, is
  1. carried by the rules for its types — the table below;
  2. left out by a general rule: an override (the operation of the class that declares the
     method: a call of it runs the method of the object's own class), what is not public — but
     of a class a caller derives from, below —, an operator, a copy or a move, a destructor, a
     nested type, a static datum that is not a constant of its own class, what the compiler
     writes implicitly;
  3. or named in `exclude` of the rules, with a reason — the description lists it (`excluded`).
- **A template** has no form outside C++ and is always named in `exclude`, with what a caller of
  another language uses in its place.

What is none of these stops the extraction with the place, the name and the reason:

```
PandaUI/Elements/Label.hpp:69: PandaUI::Label::setList(std::map<int, float>): the parameter 'list': 'std::map<int, float>' is a std::map: there is no rule for it
extract.py: 1 member(s) of the exported API have no rule. Give its type a rule (bindings/api/extract.py) or leave the member out in the rules, with the reason.
```

So does a line of the rules that names nothing — an exclusion, a nullable parameter, a callback
of a worker: a line does not outlive what it was for. A new method of an exported class, and a
new header of the library, reach every language by a rebuild, with no wrapper written by hand,
as long as their types have rules; a type without one is a decision the build asks for — a rule,
or a reason to leave the member out. A reason is what a caller of another language does in its
place, never "not yet".

The keys of the rules:

| Key | What it names |
| --- | --- |
| `library`, `namespace`, `abi` | the library, its C++ namespace, and under `abi` the version of the conventions, the prefixes and the name of the C module |
| `headers` | the headers that are exported, in the order of the description |
| `objects` | the classes held by reference (`View`, `Button`) |
| `values` | the classes copied by value that are more than their fields (`Animation`, `ThemeColor`); a structure of public fields is a value by itself, found by its use |
| `parts` | a class that is a part of an object, reached by reference through it (`View::layout()` is a `Layout`, `Context::getRenderer()` a `UIRenderer`): what it does is done to the object |
| `borrowed` | an object the library owns and lends (`Context`): its `class`, and `alive` — the function of the library that says whether the object at an address is still there |
| `handles` | the types that are a number naming a thing the library keeps (`EntityHandle`) |
| `protocols` | the classes the code of a caller derives from (`View`, `Script`): the virtual methods of one are a table of functions, and one that is among `objects` is made from such a table (below, "A class a caller derives from") |
| `openEnums` | the enums whose values are more than their cases (`FontFamily`: a family a program registered) |
| `nullable` | what is held by `std::shared_ptr` and may be none: `{"member", "parameter"}` or `{"member", "result": true}`. A raw pointer is nullable by itself, a reference never is |
| `foreign` | a `prefix` of the types of another library the C++ code is written with (`glm::`): a member written with one is left out, and what it does has a member written with the types of the library |
| `adopt` | a `namespace` of another library whose types are types of this one, and the name they have here (`Fern::Net` `as` `Net`) |
| `imports` | a library whose types this one names as they are (the game API names a font and a picture of `PandaUI`): its description is given to the extraction (`--import`), the header includes the header of that library and the module of a language imports its module |
| `worker` | a callback the library calls on a thread of its own (the work of a job): `member`, `parameter`, `reason`. Nothing of a signature says it |
| `anyThread` | a `member` or a `namespace` of functions that may be called on any thread (arithmetic, a line of the log), with the `reason`: the rest of an API belongs to one thread |
| `names` | by language, the names of members that do not follow from the C++ ones (below, "The names of a language") |
| `exclude` | what is left out, each with its `reason`: a `header` (or a folder of them, `…/`) with all it declares, a `namespace`, a `type` with every member written with it, or a `member` — by its name, or by its parameters where one overload of several is meant |

A part of a library that lives apart from it — a module of an engine — adds a rules file of its
own: the extraction takes several (`--rules`, the first names the library) and joins their
lists.

### The names of a language

A generator makes the name of a member from its C++ name and the names of its parameters, by the
rules of its language. Swift says more in a name than C++ does: which word goes before which
argument (`insertSubview(_:aboveSubview:)`), and whether a call without arguments is a property.
Where the name made is not the one of UIKit, `names` says it:

```json
"names": {"swift": {
    "View::insertSubviewAbove": "insertSubview(_:aboveSubview:)",
    "View::canBecomeFocused": "canBecomeFocused",
    "Layout::setMargin(Edge, float)": "setMargin(_:to:)",
    "AffineTransform::rotationAngle": "init(rotationAngle:)"
}}
```

The key is the member of C++, with the types of its parameters where one overload of several is
meant. The value is the name with a label for every argument (`_` — none), as many as the member
takes; without the parentheses it is a property that is read — of a method a class of the caller
overrides too (`open var canBecomeFocused`) —, and `init(…)` makes a static function that makes
a value of its class an initializer. A line that names no member, or has labels for another
number of arguments, stops the build. The names are of one language and no other generator reads
them: a language that wants a table of its own adds its key.

| In C++ | In the description | In C |
| --- | --- | --- |
| `bool`, `int`, `float`, `size_t`, the fixed-width numbers | a number | the fixed-width type |
| `std::string`, `std::string_view`, by value or `const &`; `const char *`; `std::filesystem::path` | `string` | in: `const char *` and `size_t <name>_length`; out: `PUString` |
| an enum; one with `operator\|` is a set | `enum` | a typedef of its underlying type and a macro per case |
| a structure of public numbers, enums, handles, arrays of numbers and such structures | `struct` | a structure, and `pandaui_<struct>_default()`; its methods are functions that take it |
| a type of `handles` | `handle` | a typedef of its number; 0 names nothing |
| `void *` | `token`: an address the library keeps for its caller and never looks behind (an item of a tree) | `void *` |
| `std::vector<T>` of numbers, enums, handles, structures, texts, tokens, objects or values | `list` | out: `PU<T>List`, `items` and `count`, released by `pandaui_list_release` — the references and the values in it are the caller's, each released; in: the items and `size_t <name>_count` |
| `std::span<const T>` of numbers, as a parameter | `list` with `span` | the items and their count, read during the call |
| `T &` of a number, an enum, a handle, a structure or a value; `T *` of a plain one (`Error *error = nullptr`) | the parameter with `access: inout` | `T *`, a place of the caller: read and written |
| `std::optional<T>` of a plain value | the value with `optional` | in: a pointer, null for none; out: `bool`, and the value written to `result` |
| `std::optional<T>`, `const T *` returned, of a value | the value with `nullable` | a value, or null |
| `std::shared_ptr<T>`, `T &`, `T *` of a class of `objects` | `object` | `PU<T> *`; `T *` may be null |
| a class of `values` or a structure of fields that are more than plain — texts, lists, objects, values, functions —, by value or `const &` | `value` | `PU<T> *` the caller owns, `const PU<T> *` as an argument; a field is a property |
| a class that forbids its copy (`Group(const Group &) = delete`) | a value of one owner | made, used where it is and released: never copied |
| `T &`, `T *` of a class of `borrowed` | `borrowed` | `PU<T> *`, lent: nothing is released, and a call through one that is gone fails |
| `T &` of a class of `parts`, returned | `part` | the operations of the part take the object: `pandaui_layout_set_padding(view, …)` |
| `std::function<R(…)>` by value | a `retained` callback | `{context, invoke, release}` |
| `const std::function<R(…)> &` | a `scoped` callback | `{context, invoke}` |
| a static constant of a value class, of its own type; a constant of a namespace | a constant | a function that returns a copy |
| `setX(T)` with `getX()`, `isX()` or `x()` of the same type; of several `setX` the one of the type that is read | a property | two functions |

A callback returns nothing, a number, a text or an object; its parameters are what a function
takes, an object by reference.

What stays C++ alone, each named in the rules with this reason: the host of the windows and the
renderer behind it (`PandaUI/backends`) — the vertices and the commands of a frame, its
projection, where it begins and ends —, with the function a window asks its host for a face of
a font by (`Context::setFontLoader`); what a view adds to `View` by a second base class (the
protocol of typed text) and the animated value a view keeps (a template: a view of another
language moves a value of its own in `update`, or animates what a view has); a template; a
pointer to a member.

### A class a caller derives from

A class of `protocols` is described by its virtual methods, public and protected, together with
those the classes derived from it add (`Control::setHighlighted`): in C they are one table of
functions (`PUViewMethods`), each taking the caller's object as `self`. For a class that is among
`objects` too (`View`) the library makes the objects, in one of two ways.

- **With a table, and the object owns what its methods are called with.**
  `pandaui_view_create_with_methods(methods, self, release)` makes a `View` whose virtual methods
  are those of the table. An object of a class derived from it — a button of one's own — is begun
  first: `pandaui_view_begin_with_methods(methods, self, release)` says that the next object a
  `create` function makes on this thread, of `View` or of any class derived from it, has the
  methods of the table over those of its class. The object owns `self`: `release` is called once,
  when the object goes — or at once, when it was not made, whatever stopped it. `self` keeps no
  reference to the object; every method is given the object next to `self`, lent for the call.
  The way of a language that has no classes: C, Zig, the trait of Rust.
- **For a peer, which owns the object.** A peer is an object of the caller that is the object
  of the library for its language: an instance of a class of Swift derived from `View`, or
  from `Button`. `pandaui_view_peer_begin()` says that the next object is made for a peer, and
  `pandaui_view_peer_attach(object, methods, peer, retain, release)` names the peer. What
  `create` returned is then the address of the object and nothing to release: the peer lets
  the object go (`pandaui_view_peer_destroy`) when nothing holds the peer any more. Whatever
  of the library holds the object — the view it is in, a callback, a reference a function
  returned — holds the peer instead: `retain` is called when the first of them takes hold and
  `release` when the last one lets go. So the two are one object with one lifetime, and
  neither keeps the other alive in a circle. `pandaui_view_peer_object` gives the peer of a
  view, so a language hands back the object it made and not another one for the same view.
  `methods` is the table of the class of the peer, called with the peer as `self`; it is not
  copied, and null for a class that overrides nothing. The way of a language whose objects are
  counted.
- An entry left null is the method of the class of the library itself. A method of the table
  that does a part of the work calls the class for the rest: `pandaui_view_base_<method>`, one
  for every entry — the method of the class the object was made as, whatever the table has.
  For an object that is none of one's own the function is the method of the object.
- An entry that a derived class adds is called for the objects of that class, with a reference
  of it (`PUControl *`), and is nothing for an object of another one. A setter that is virtual is
  an entry like any method: `set_highlighted` is called by the code of the caller and by the
  library, and `pandaui_control_base_set_highlighted` does what a `Control` does.
- What a class keeps for the classes derived from it — a protected method that is not virtual —
  is a function like the others. `pandaui_view_methods_self` gives the `self` of an object made
  with a table and the peer of one made for a peer, and null for another.
- The class of the protocol is made without arguments and has no base class, and no two virtual
  methods of the hierarchy share a name: a table has one entry for a name. A method returns
  nothing, a plain value, a text or an object, and takes what a callback takes. A class of the
  library that overrides a method of the table has it public or protected, never private: the
  object of one's own calls it as the method of its class.
- The library names an object by a weak reference in a few places (the view a drag began in,
  the button a dropdown belongs to). For an object of a peer such a reference lasts while
  something of the library holds the object, and every one of them is taken while the view is
  in a window, which holds it.

A view so made is a view of its class for everything else: it is added to a view, laid out,
found by a press, and `pandaui_view_class_name` says `View`, or `Button`. It draws in `draw`
with the renderer of its window — a part of `Context`
(`pandaui_ui_renderer_draw_rounded_rect(context, …)`), reached through
`pandaui_view_get_context`, which is null until the view is in a window — and says its size in
`intrinsic_content_size`.

A class of `protocols` that is no object of the library (`Script` of the game API) is the
table alone: what makes an object of it, and what the object is, is written by hand over the
table by the library that has it.

## The C ABI

`CPandaUI/CPandaUI.h` is C99 and says the conventions at its top; `abi.version` counts them.
What it has for C11 alone — the casts to a base class from any class derived from it — are
macros a caller uses or leaves.

- **Objects.** An object is held through a reference (`PUView *`): one owner of the object. A
  reference a function returns belongs to the caller, who releases it once
  (`pandaui_view_release`). A reference passed to a function or to a callback is lent for the
  call; what keeps the object takes its own (`pandaui_view_retain`). A reference to a class is a
  reference to its base classes (`pandaui_button_as_view`); passed as a class the object is not,
  it is an error of the call. For a base class that has derived ones the header has the same
  cast for a reference to any of them, a macro of C11 (`pandaui_as_view(object)`,
  `pandaui_as_control(object)`): a reference to a class that is not derived from the base does
  not compile. The other way is asked: `pandaui_view_as_label(view)` is the same reference as
  one to a `Label`, or null when the object is no label — no error either way, and no reference
  more to release. `pandaui_view_class_name` and `pandaui_view_identity` say what the object is
  and whether two references are one object.
- **Values.** A value of a class (`PUAnimation *`) is a copy the caller owns, released by the
  function of its type; passed to a function it stays the caller's.
- **Handles.** A handle (`BBEntityHandle`) is the number of something the library holds; 0 names
  nothing. Nothing is owned through it.
- **Strings** are UTF-8. In: the bytes and their count, no terminating zero needed. Out: a
  `PUString` the caller releases (`pandaui_string_release`).
- **Lists.** A list comes out as its items and their count (`BBEntityHandleList`); the caller
  releases the items (`bamboo_list_release`). A list without items has none to release.
- **Places.** A parameter that is a pointer to a number, a handle or a structure is a place of
  the caller: the function reads it and writes it. It is never null.
- **Defaults.** Every argument is written. Where the library has a default for a parameter the
  comment of the function names it (`// The defaults: spacing 0.`): what the bindings of the
  other languages pass for an argument that is left out. A default that is a call of C++
  (`tint = Color::white()`) is not carried, and such a parameter is required everywhere; Swift
  has the spelling without it written by hand.
- **Callbacks.** A function with a context. One the library keeps has `release`, called exactly
  once when the library lets the callback go — replaced, removed, or with the object that held
  it, whether `invoke` was ever called or not, and also when the call that passed it failed. A
  callback without `release` is called before the function returns, or not at all. A null
  `invoke` is no callback.
- **Classes a caller derives from.** A table of functions, the methods of the class
  (`PUViewMethods`), and an object made with one (`pandaui_view_create_with_methods`,
  `pandaui_view_begin_with_methods`) or for an object of the caller that owns it
  (`pandaui_view_peer_begin`, `pandaui_view_peer_attach`): above, "A class a caller derives from". What a method is given is lent for the call; a
  string or a reference it returns is one of its own, as of a callback. The reference of an
  object made for a peer is its address: it is not released (an error of the call), and what
  takes a reference of its own (`pandaui_view_retain`) holds the peer.
- **Errors.** No exception leaves a function. A call that fails does nothing more and returns
  zero — no object, an empty string, a zeroed structure — and the first failure of a thread is
  kept until `pandaui_error_take` reads it: the code (`PU_ERROR_NULL_ARGUMENT`,
  `PU_ERROR_INVALID_ARGUMENT`, `PU_ERROR_FAILED`) and a message.
- **Threads.** Everything is called on one thread — the one that runs the interface and the
  game — but what the description marks: a function that may be called on any thread
  (`"thread": "any"`), and a callback the library calls on a thread of its own, which has a type
  of its own (`BBWorker…Callback`). A language that guards the thread lets the first be and
  tells the second apart.
- **Versions.** `pandaui_abi_version()` and `pandaui_api_signature()` answer for the library; the
  macros of the header for what the caller was compiled against. A module compares them once.

Names: `pandaui_<class>_<member>` in snake case, `_create` for a constructor,
`<prefix>_<namespace>_<function>` for a function of a namespace (`bamboo_world_api_load`); of
the overloads of a name the first declared keeps the plain symbol and each of the others says
what it takes that the first does not (`pandaui_view_set_scale`, `pandaui_view_set_scale_x_y`;
`bamboo_net_udp_socket_send_to(to, bytes)`, `bamboo_net_udp_socket_send_to_text(to, text)`), so
an overload added later renames nothing. A constructor says all it takes
(`pandaui_rect_create_with_x_y_width_height`). Types are `PU<Name>`, the cases of an enum `PU_<ENUM>_<CASE>`. A member of a
structure and a parameter keep the names the library gives them, a parameter in snake case.

The runtime every adapter stands on — the string, the list, the error of a thread, the boxes of
the references — is written per library from `c/src/Runtime.hpp.in` and `Runtime.cpp.in`
(`CPandaUIRuntime.hpp`): two libraries of one program have two runtimes and share no symbol.

A client that loads the shared library, in Python:

```python
library = ctypes.CDLL("libCPandaUI.dylib")
label = library.pandaui_label_create()
text = "Привет".encode("utf-8")
library.pandaui_label_set_text(label, text, len(text))
library.pandaui_view_release(label)
```

### The host

The window of a program is reached from the other language too: `Window` is an exported value
(`pandaui_window_main`, `pandaui_window_set_root_view`), and a program whose window the engine
owns — a game — gives it its root view that way. The host of an interface is the code that owns
the window itself, in C++ with the same copy of PandaUI as the adapter: `CPandaUI/Host.hpp`
turns a reference into the view of the library and back — the same object, its owners kept:

```cpp
#include <CPandaUI/Host.hpp>

PUView *root = makeScreen();               // a function of the other language
window.setRootView(CPandaUI::view(root));  // PandaUI::Window, or Context::setRootView
pandaui_view_release(root);                // the window holds the view now

PUView *again = CPandaUI::reference(window.context().getRootView());  // and the other way
```

## Swift

`import PandaUI` reads like UIKit: the names are its names, a property is a property, a view of
one's own is a subclass. The module is two written sources, `PandaUI.swift` and `Runtime.swift`
(what the first stands on: made per library from `swift/Runtime.swift.in`, so two modules of one
program share nothing), and those of `swift/Sources`, written by hand: `Conveniences.swift` has
what only Swift can say — a number where a length is asked for (`layout.width = 120`), the edges
of a layout as properties, `UIView.animate` in its spellings, a plain color where one of the
theme is asked for (`.white`), the initializers with a closure or a list of views. It imports the
C module `CPandaUI` and nothing else — no Foundation.

- The whole API is `@MainActor`. A class of the library is a class of Swift with the same base
  class. `View` and the classes derived from it are `open`, as the classes of UIKit are, and
  an object made in Swift — `Button(title: "Play")`, or an instance of a class of the game — is
  the object of the library (its peer: "A class a caller derives from"). It lives while Swift
  or the library uses it, and the library hands the same object back wherever it names the
  view — `subviews`, `superview`, `hitTest`, the sender of a callback —, so `===` holds and
  what a class of the game keeps in it is there. An object the library made itself (the label
  inside a button) comes as an object of its real class that is one reference to it, made anew
  each time it is handed out. `==` and the hash are by the object of the library for both
  kinds: views are compared with `==`, found in an array and kept in a `Set`. The classes of
  the other hierarchies (`FontAtlas`, `CollectionViewLayout`) are `public` references compared
  the same way, and an object the library lends (`Context`) is a structure of its address,
  `Hashable` too.
- The library keeps the closures. A handler set on a button lives while the button has it; what
  the closure captured is released when the library lets it go. `animate` makes the changes at
  once; its completion is called later, or released without a call when the window is closed
  first.
- Names: `getAlpha`/`setAlpha` are the property `alpha`, `isHidden`/`setHidden` the property
  `isHidden`, `getSubviews` alone a property that is read; a method keeps its name. The first
  argument has no label when it is a view or the only thing passed besides closures
  (`addSubview(view)`, `setOnClick { … }`), a constructor and a static function name every
  argument; the first argument of a function of a namespace has no label
  (`WorldAPI.findByTag("Player")`). What UIKit calls otherwise has its line in the table of names
  (above). A default value that is a literal is carried. An integer is `Int`. An enum is an
  `enum`, a set an `OptionSet`, an open enum a structure with a raw value. A closure is set by a
  method and not read back (`setOnValueChanged`): nothing of C gives a closure of Swift back.
- A plain structure (`Point`, `Rect`, `EdgeInsets`) belongs to no actor; an operation of one that
  takes or gives an object of the library does (`event.location(in: self)`). A part of an object
  is a value that names it, so what is set through it is set on the object:
  `view.layer.cornerRadius = 8` on a constant `view`, `Window.main.rootView = screen`.
- Inside a class derived from `View` the bare name `animate` is the method of the class:
  `View.animate(withDuration:)`, or `View.animate(.spring(response: 0.4)) { … }` with an
  `Animation` of the library, is what is called there.
- A namespace of functions is an `enum` without cases with static functions. A handle is a
  structure of its number that conforms to `Handle` (`id`, `isValid`), with an initializer from a
  number only where the library lets a caller make one; a list is an array; a parameter the
  function writes to is `inout`.
- A view of one's own is a class derived from `View`, or from any class derived from it:
  `final class Dial: View`. It has the stored properties of the game and makes itself with
  `super.init()` or `super.init(frame:)`; a class derived from one with constructors of its own
  overrides the one it is made with (`override init() { super.init(title: "Play") }`). It
  overrides what the library calls — `update`, `draw`, `layoutSubviews`, `pointerDown`: every
  virtual method of its class is `open` —, and `super` is the rest of the work. A virtual setter
  and a getter that is virtual are `open` properties: `override var isHighlighted: Bool { didSet
  { … } }` is called when a press comes and goes, `override var intrinsicContentSize: Size` says
  the size of the view. The other properties are not to be overridden: nothing of the library
  would call what overrides them. A `deinit` is written `isolated deinit`: a view ends on the
  main actor. It draws with `context?.renderer`. A class of `protocols` that is the table alone
  is filled by sources written by hand (the `Script` of the game API).
- A failure of a call is a mistake of the program: it stops with the message of the library.
- The module checks once that the library it is linked with was made from the description its
  sources were made from, and stops with both signatures when it was not.

```swift
import PandaUI

@MainActor
public func makeScreen() -> View {
    let label = Label(text: "Hello")
    label.font = .boldSystemFont(ofSize: 28)

    let button = Button(title: "Turn") { _ in
        View.animate(withDuration: 0.6) {
            label.transform = AffineTransform(rotationAngle: .pi / 2)
        } completion: { _ in
            label.text = "Turned"
        }
    }

    let screen = StackView(axis: .vertical, spacing: 24, arrangedSubviews: [label, button])
    screen.alignment = .center
    screen.backgroundColor = .windowBackground
    return screen
}

/// A view of one's own: drawn in its bounds, pressed where a finger comes down.
final class Dial: View {
    var angle: Float = 0 { didSet { setNeedsDisplay() } }

    override func draw(_ bounds: Rect) {
        context?.renderer.drawRoundedRect(bounds, cornerRadius: 8, color: .orange)
    }

    override func pointerDown(_ event: inout PointerEvent) -> Bool {
        angle = event.location(in: self).x / bounds.width
        return true
    }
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

A build that compiles Swift this way writes how: `<build>/swift/compile_commands.json`, an
entry a source with the compiler of the toolchain, the SDK, the import paths and every source of
its module — what SourceKit-LSP needs to complete and explain the modules in an editor
(`compilationDatabase.searchPaths` of a `.sourcekit-lsp/config.json` names the folder).

That build is for the platform of the tree: macOS and iOS — a device or a simulator, by the SDK
the tree names (`CMAKE_OSX_SYSROOT`), one architecture a tree —, Linux and Windows. The Windows
part is written by the rules of the toolchain and was never run. A project with a Swift target
of its own compiles the sources instead: `-DPANDAUI_BINDINGS=swift -DPANDAUI_SWIFT_MODULE=OFF`
asks for no `swiftc`, and

```cmake
get_target_property(sources PandaUISwiftSources BINDINGS_SWIFT_SOURCES)
get_target_property(module_directory CPandaUI BINDINGS_MODULE_DIRECTORY)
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

## Rust

`use pandaui::*` — the crate `pandaui` (`rust/crate`: `Cargo.toml` and `src/lib.rs`, written by
hand) with two written modules next to its root: `generated.rs`, the API, and `runtime.rs`, what
it stands on (made per library from `rust/runtime.rs.in`). The crate has no dependency and
links nothing itself: the program it is a part of is linked with `CPandaUI`. Edition 2021, Rust
1.85 or newer.

- A class of the library is a structure that holds one reference to the object: `clone` gives
  one more reference to the same object, `Drop` releases it. A class dereferences to its base
  class (`Deref`), so what a `View` has is called on a `Label` and a `&Label` is passed where a
  `&View` is asked for; the other way is `Label::try_from(view)`. `is_same` says whether two
  values are one object. The little `src/lib.rs` adds: a number is a `Length` of so many points
  and the radius of all four corners, a plain color is a `ThemeColor` (`120.0.into()`), and two
  colors of the theme are compared with `==`.
- The library keeps the closures: `set_on_click(impl Fn(&Button) + 'static)`. What a closure
  captured is dropped when the library lets it go. A setter of a closure has its `clear_…`
  (`clear_on_click()`), which takes the closure back: nothing is called any more. A closure
  the library may be given none of — its default value in C++ is the empty one — is an
  `Option<Box<dyn Fn(…)>>`. A closure the call itself runs (`animate`) is an `impl FnMut()`.
- Names: a method and a function in snake case (`set_accessibility_identifier`), a getter by the name of
  its property (`rotation()`, `is_hidden()`) and a setter `set_…`; a constructor is `new`, the
  others say their parameters (`Label::with_text`); of the overloads of a name the first keeps
  the plain name and the others say what they take that the first does not, as in C. A member of a structure is in
  snake case, a case of an enum in camel case (`Key::LeftShift`), a set of flags is a structure
  with constants, `|` and `contains`, an open enum a structure of its number. A word of the
  language gets an underscore (`type_`). Rust has no default arguments: every argument is
  written, and the comment of a function says what the library gives one left out in C++.
- A namespace of functions is an `enum` without cases with associated functions
  (`WorldAPI::load`). A handle is a structure of its number that implements `Handle` (`id`,
  `is_valid`), with `new` only where the library lets a caller make one; a list is a `Vec`; a
  parameter the function writes to is `&mut`.
- A view of one's own is a `View` made with a value of its methods, `View::with_methods(dial)`,
  which the view owns and lends back (`view.methods::<Dial>()`). The value implements the trait
  `ViewMethods`: every method of it is the method of the class itself until the implementation
  has its own, which is given the view and calls `view.base_draw(bounds)` for the rest of the
  work. A method takes `&self` — what it changes is in a `Cell` — and draws with
  `view.context()` and its `renderer()`. An object of another class with such methods — a
  button of one's own — is `View::derived(methods, || Button::with_title("Play"))`: the closure
  makes the object with a constructor of its class and the result is a `Button`; the methods a
  `Control` adds are given a `&Control` (`set_highlighted`, `control.base_set_highlighted(…)`).
- A failure of a call is a mistake of the program: it panics with the message of the library.
  A panic inside a closure the library calls does not cross into the library: it is reported
  as every panic is and the call returns.
- The crate checks once that the library it is linked with was made from the description its
  sources were made from, and panics with both signatures when it was not.

`rust/Generate.cmake` is the step (`pandaui_bindings_rust_crate`): it puts the crate together
in the build tree and, where cargo is found, compiles it (`cargo check --offline`), so sources
that do not compile are not handed on. Without cargo the crate is written and not compiled. A
package carries the crate as sources; a program takes it as a dependency by its path.

## Adding a language

1. A folder `bindings/<language>` with its generator — a program that takes
   `--description PandaUI.api.json` and writes the sources of the module — and a `CMakeLists.txt`
   that runs it and builds or exposes the result. The step is a function of a `Generate.cmake`
   in the folder when a library that stands on PandaUI is to make its own module with it.
2. `-DPANDAUI_BINDINGS=<language>`.

Nothing else changes: not `extract.py`, not the generator of C, not the generator of another
language, not the CMake file of this folder — Rust was added so. A language that reads the
headers of C itself needs no folder here at all: it is given `CPandaUI.h` and the library (Zig
in the PandaSDK of the engine is such a language). A generator is run by hand the same way:

```sh
python3 bindings/swift/generate.py --description PandaUI.api.json --output out/PandaUI.swift --runtime out/Runtime.swift
python3 bindings/rust/generate.py --description PandaUI.api.json --output out/generated.rs --runtime out/runtime.rs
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
C++; a client in Python writes and reads a text in Cyrillic, gets errors for misuse, asks a
reference for its class, makes a view and a button with a table of a few methods — the others
are answered by the class itself, and `release` is called once, with the last reference — and
objects for peers; the generator of Swift runs alone on a saved description; the build with Rust
makes the same description and header, its crate compiles and is what the generator of Rust
writes alone, and a program in Rust on the shared library reads back a text in Cyrillic, asks an
object for its class, sees a closure released when it is replaced and with its button, makes a
button of its own that takes its methods with it, and gets the words of the library in the panic
of a refused call; a property added to a header reaches Swift by a
rebuild; a signature without a rule stops the build with its name and the reason; the screen of
the example is pressed, turns and completes, and a window closed in the middle of a turn
releases its handlers. What compiles Swift runs where `swiftc` is found, what compiles Rust
where cargo is found, and each is reported as skipped elsewhere.

How much of the API a program calls is measured with libraries built with
`PANDAUI_BINDINGS_TRACE`: the names the program wrote, against the functions the header
declares — and, for a language with a module of its own, against the functions its module
names, as some have no use there (the copy of a value that is a structure of the language).

```sh
cmake -S PandaUI -B build-trace -DPANDAUI_BINDINGS=c -DPANDAUI_BINDINGS_TRACE=ON
cmake --build build-trace --target CPandaUI
PANDAUI_BINDINGS_TRACE=/tmp/called.txt ./a-program-linked-with-that-library
```
