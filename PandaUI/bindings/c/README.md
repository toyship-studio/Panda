# The C ABI

`CPandaUI/CPandaUI.h` is C99 and says these conventions at its top; `abi.version` of the rules counts them.
What all this is for: [the overview](../README.md).

```c
PULabel *label = pandaui_label_create();
pandaui_label_set_text(label, "Привет", strlen("Привет"));
pandaui_view_add_subview(parent, pandaui_as_view(label));   /* the parent holds the view now */
pandaui_view_release(pandaui_as_view(label));
```

## The conventions

- **Objects.** `PUView *` is a reference, one owner of the object. One a function returns belongs to the
  caller, who releases it once by the function of the topmost base class. One passed to a function or to a
  callback is lent for the call.
- **Classes.** A reference to a class is one to its base classes (`pandaui_button_as_view`), and C11 has a
  macro that takes any derived class (`pandaui_as_view`). The other way is asked:
  `pandaui_view_as_label(view)` is the same reference, or null when the object is no label.
- **Values.** `PUAnimation *` is a copy the caller owns and releases.
- **Handles.** The number of a thing the library holds; 0 names nothing. Nothing is owned through it.
- **Texts** are UTF-8. In: the bytes and their count, no zero at the end. Out: a `PUString` to release.
- **Lists** come out as items and a count; the items are released by `pandaui_list_release`.
- **Places.** A pointer to a number, a handle or a structure is read and written, and is never null.
- **Defaults.** Every argument is written. The comment of a function names what C++ would take; a default that
  is a call of C++ is not carried.
- **Callbacks.** A function with a context. One the library keeps has `release`, called exactly once when it
  lets go: replaced, removed, gone with its object, and also when the call that passed it failed. One without
  `release` is called before the function returns, or not at all.
- **Errors.** No exception leaves a function. A call that fails does nothing more and returns zero. The first
  failure of a thread is kept until `pandaui_error_take`: a code and a message.
- **Threads.** Everything runs on the thread of the interface, but for what the description marks
  (`"thread": "any"`) and the callbacks of a worker, which have types of their own.
- **Versions.** `pandaui_abi_version()` and `pandaui_api_signature()` answer for the library, the macros of
  the header for what the caller was compiled against. A module compares them once.

**Names.** `pandaui_<class>_<member>`, `_create` for a constructor, `<prefix>_<namespace>_<function>` for a
namespace. Of several overloads the first declared keeps the plain name and the others say what they take that
it does not (`pandaui_view_set_scale`, `pandaui_view_set_scale_x_y`), so an overload added later renames
nothing. Types are `PU<Name>`, cases `PU_<ENUM>_<CASE>`.

The runtime under the adapter is written per library (`src/Runtime.*.in`): two libraries of one program share
no symbol.

## A class a caller derives from

The virtual methods of a class of `protocols`, public and protected, are one table of functions
(`PUViewMethods`), each with the object of the caller as `self`. An entry left null is the method of the class
itself, and `pandaui_view_base_<method>` calls that method from one's own.

An object is made with a table in one of two ways:

| | For a language without classes: C, Zig, the trait of Rust | For one whose objects are counted: Swift |
| --- | --- | --- |
| Who owns whom | the object owns `self` and releases it once | the peer, an object of the language, owns the object |
| How | `pandaui_view_create_with_methods(methods, self, release)`; for a derived class `pandaui_view_begin_with_methods(…)` before its `create` | `pandaui_view_peer_begin()`, the `create`, then `pandaui_view_peer_attach(object, methods, peer, retain, release)` |
| The object of the caller | `pandaui_view_methods_self` | `pandaui_view_peer_object` |
| Its end | the last reference | `pandaui_view_peer_destroy`, when nothing holds the peer |

- What `create` returned for a peer is an address and nothing to release. Whatever of the library holds the
  object holds the peer instead: `retain` with the first holder, `release` with the last. So the two are one
  object, and neither keeps the other alive in a circle.
- An entry a derived class adds is called for objects of that class only, with a reference of it
  (`PUControl *`). A virtual setter is an entry like any method.
- The class of a protocol is made without arguments, has no base class, and no two virtual methods of its
  hierarchy share a name. A class that overrides one has it public or protected.
- A class that is no object of the library (`Script` of the game API) is the table alone: the library that has
  it writes by hand what makes an object.

## The host

The code that owns the window is C++ with the same copy of PandaUI. `CPandaUI/Host.hpp` turns a reference into
the view of the library and back:

```cpp
#include <CPandaUI/Host.hpp>

PUView *root = makeScreen();               // a function of the other language
window.setRootView(CPandaUI::view(root));  // PandaUI::Window, or Context::setRootView
pandaui_view_release(root);                // the window holds the view now

PUView *again = CPandaUI::reference(window.context().getRootView());
```

Where the window is the engine's, as in a game, the other language does it alone: `pandaui_window_main`,
`pandaui_window_set_root_view`.
