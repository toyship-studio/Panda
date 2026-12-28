# PandaUI in Swift

`import PandaUI` reads like UIKit: its names, properties for properties, a subclass for a view of one's own.
What all this is for: [the overview](../README.md).

```swift
import PandaUI

@MainActor
public func makeScreen() -> View {
    let label = Label(text: "Hello")
    label.font = .boldSystemFont(ofSize: 28)

    let button = Button(title: "Turn") { _ in
        View.animate(withDuration: 0.6) {
            label.transform = AffineTransform(rotationAngle: .pi / 2)
        }
    }
    return StackView(axis: .vertical, spacing: 24, arrangedSubviews: [label, button])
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

The module is `PandaUI.swift` and `PandaUIRuntime.swift`, both written, and `Sources/Conveniences.swift`, by hand: what
only Swift can say (`layout.width = 120`, `UIView.animate` in its spellings, `.white` for a color of the theme).
It imports `CPandaUI` and nothing else, no Foundation.

- The whole API is `@MainActor`. `View` and the classes derived from it are `open`.
- **An object made in Swift is the object of the library** (its peer: [c/README.md](../c/README.md)). It lives
  while Swift or the library uses it, and the same one comes back from `subviews` or a callback, so `===` holds.
  An object the library made itself comes as a new reference each time: compare views with `==`.
- The library keeps a closure and releases what it captured when it lets go. A closure is set by a method and
  not read back.
- **Names.** `getAlpha`/`setAlpha` are the property `alpha`. The first argument has no label when it is a view or
  the only thing besides closures; a constructor names every argument. What UIKit calls otherwise has a line in
  `names` of the rules. An integer is `Int`, a set an `OptionSet`, an open enum a structure with a raw value.
- A part of an object names it, so `view.layer.cornerRadius = 8` works on a constant `view`.
- A namespace is an `enum` without cases, a handle a structure that conforms to `Handle`, a list an array, a
  parameter that is written to `inout`.
- **A view of one's own** overrides what the library calls: every virtual method is `open`, and so are the
  virtual setters and getters (`isHighlighted`, `intrinsicContentSize`). No other property is to be overridden:
  nothing would call it. A `deinit` is written `isolated deinit`.
- Inside a class derived from `View` the bare `animate` is the method of the class: write `View.animate(…)`.
- **A failed call is a mistake of the program** and stops it with the message of the library.
- The module checks once that the library was made from the same description, and stops when it was not.

The host takes the root view from a C function. `ROOT_VIEWS` below writes one; by hand it is
`@_spi(Host) import PandaUI` and `retainedHandle()`.

## Building

`PandaUISwift.cmake` compiles Swift by `swiftc` in custom commands, so any generator of CMake does:

```cmake
include("${PandaUI_SOURCE_DIR}/bindings/swift/PandaUISwift.cmake")
pandaui_add_swift_library(Screens
    SOURCES Screen.swift
    ROOT_VIEWS make_screen=makeScreen     # the C function make_screen()
)
target_link_libraries(App PRIVATE Screens PandaUIGlfwOpenGL)
```

It is for the platform of the tree, one architecture a tree: macOS, iOS, Linux, Windows (written by the rules of
the toolchain, never run). `<build>/swift/compile_commands.json` is what SourceKit-LSP needs in an editor.

A project with a Swift target of its own compiles the sources: `-DPANDAUI_SWIFT_MODULE=OFF`, and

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

A package carries the sources, never a compiled module: that is of one version of the compiler.
`examples/hello-swift` is the whole of it: a screen in Swift and a host with GLFW and OpenGL.
