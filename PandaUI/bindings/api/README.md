# The description of the API and its rules

`extract.py` reads the headers of the library with Clang and writes `PandaUI.api.json`, the only thing a
generator reads. `rules.json` says what each thing of the library is. What all this is for:
[the overview](../README.md).

## What is exported

**Everything public, or the build stops.** Nothing is exported or dropped because the rules forgot it.

- Every header is named in `headers` of the rules, or in `exclude`.
- Every type an exported header declares is exported: named in the rules, found by its use, or taken for what
  it is — an enum, a plain structure, a value of fields, a class of static functions (a namespace).
- Every public member is carried by the rules for its types ("The types"), or named in `exclude` with a
  reason. Left out without a word: an override, an operator, a copy or a move, a destructor, a nested type,
  what the compiler writes, and what is not public — but for a class a caller derives from.
- A template has no form outside C++: it is always in `exclude`.

What is none of these stops the extraction:

```
PandaUI/Elements/Label.hpp:69: PandaUI::Label::setList(std::map<int, float>): the parameter 'list': 'std::map<int, float>' is a std::map: there is no rule for it
```

- A new method or type with known parts reaches every language by a rebuild, with nothing written by hand.
- A line of the rules that names nothing is an error too: it does not outlive what it was for.
- A reason says what a caller of another language does instead, never "not yet".

What stays in C++ here: the host of windows and the renderer behind it, the loader of fonts, the protocol of
typed text (a second base class), a layout of one's own (a class called while the views are laid out),
animated values, templates.

## The types

| In C++ | In the description | In C |
| --- | --- | --- |
| `bool`, a number | a number | the fixed-width type |
| `std::string`, `std::string_view`, `const char *`, `std::filesystem::path` | `string` | in: `const char *`, `size_t <name>_length`; out: `PUString` |
| an enum; one with `operator\|` is a set | `enum` | a typedef and a macro per case |
| a structure of public numbers, enums, handles and such structures | `struct` | a structure and `pandaui_<struct>_default()` |
| a type of `handles` | `handle` | a typedef of its number; 0 names nothing |
| `void *` | `token`, an address the library only keeps | `void *` |
| `std::vector<T>` | `list` | out: `PU<T>List`; in: the items and `<name>_count` |
| `std::span<const T>` of numbers | `list` with `span` | the items and their count, read during the call |
| `T &` of a number, an enum, a handle, a structure or a value | the parameter with `access: inout` | `T *`, read and written |
| `std::optional<T>` of a plain value | `optional` | in: a pointer, null for none; out: `bool` and `result` |
| `std::optional<T>`, `const T *` returned, of a value | `nullable` | a value or null |
| `std::shared_ptr<T>`, `T &`, `T *` of `objects` | `object` | `PU<T> *`; a `T *` may be null |
| a class of `values`, a structure with texts, lists, objects or functions | `value` | `PU<T> *`, a copy the caller owns; a field is a property |
| a class that forbids its copy | a value of one owner | made, used where it is, released |
| `T &`, `T *` of `borrowed` | `borrowed` | `PU<T> *`, lent. A call through one that is gone fails |
| `T &` of `parts`, returned | `part` | its operations take the object: `pandaui_layout_set_padding(view, …)` |
| `std::function` by value | a `retained` callback | `{context, invoke, release}` |
| `const std::function &` | a `scoped` callback | `{context, invoke}` |
| a static constant | a constant | a function that returns a copy |
| `setX(T)` with `getX()`, `isX()` or `x()` of the same type | a property | two functions |

A callback returns nothing, a number, a text or an object.

## The rules

| Key | What it names |
| --- | --- |
| `library`, `namespace`, `abi` | the library, its namespace, the version of the conventions, the prefixes and the name of the C module |
| `headers` | the exported headers, in the order of the description |
| `objects` | classes held by reference: `View`, `Button` |
| `values` | classes copied by value that are more than their fields: `Animation`, `ThemeColor` |
| `parts` | a class reached by reference through its object: `View::layout()` is a `Layout` |
| `borrowed` | an object the library lends: its `class`, and `alive`, the function that says whether it is still there |
| `handles` | a number that names a thing the library keeps: `EntityHandle` |
| `protocols` | classes a caller derives from: `View`, `Script` ([c/README.md](../c/README.md)) |
| `openEnums` | enums whose values are more than their cases: `FontFamily` |
| `nullable` | a `shared_ptr` that may be none: a `member` and its `parameter`, or `result`. A raw pointer is nullable, a reference never |
| `foreign` | the prefix of the types of a library the C++ code is written with (`glm::`): members written with them are left out |
| `adopt` | a namespace of another library whose types are of this one: `Fern::Net` as `Net` |
| `imports` | a library whose types this one names: its description is given by `--import` |
| `worker` | a callback the library calls on a thread of its own |
| `anyThread` | functions that may be called on any thread |
| `names` | by language, the names that do not follow from C++ |
| `exclude` | what is left out, with its `reason`: a `header` (or a folder, `…/`), a `namespace`, a `type`, a `member`, by its parameters where one overload is meant |

The extraction takes several files (`--rules`, the first names the library) and joins them: a module of an
engine has its own.

### The names of a language

A generator makes a name from the C++ one and the names of the parameters. Where that is not the name of
UIKit, `names` says it:

```json
"names": {"swift": {
    "View::insertSubviewAbove": "insertSubview(_:aboveSubview:)",
    "View::canBecomeFocused": "canBecomeFocused",
    "Layout::setMargin(Edge, float)": "setMargin(_:to:)",
    "AffineTransform::rotationAngle": "init(rotationAngle:)"
}}
```

The key is the member, with its parameters where one overload is meant. The value has a label for each
argument, `_` for none; without parentheses it is a property, and `init(…)` makes an initializer of a static
function. A wrong number of labels stops the build.

## The description

It is the same bytes for the same headers and rules: no path, no date.

| Key | What it holds |
| --- | --- |
| `format` | the version of the shape of this file. A generator refuses one it does not read |
| `abi` | `version`, the conventions of the C ABI; `signature`, a hash of all a caller is compiled against; the prefixes, the module, the header |
| `runtime` | what every such library has: strings, lists, errors, the versions |
| `enums`, `handles`, `structs`, `lists`, `callbacks` | each with its C name and its parts. A callback has a `lifetime`: `retained` or `scoped` |
| `protocols` | the virtual methods of a class as a table; `pure` marks one the table has to have. For a class of `objects` also the functions that make an object with a table or for a peer, and per method the `class` that declares it and its `base` |
| `classes` | `kind`: `object`, `value`, `part`, `borrowed`; `lifetime`, `cast`, `constructors`, `constants`, `properties`, `methods` |
| `namespaces`, `functions` | functions of a namespace, with its part of the C names; free functions |
| `names`, `excluded` | the names by language; what is left out, with the reasons |

An operation — a constructor, a getter, a setter, a method, a function — has a name, `parameters`, `returns`,
its declaration (`cpp`), its symbol and signature in C (`cName`, `c`), its comment (`doc`), and a default of a
parameter where it is a literal or the empty value of its type. `access: protected` under `cpp` marks what a
class keeps for the classes derived from it.
