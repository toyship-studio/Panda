# Scripts in Swift

A project whose `"language"` is `swift` (`.Panda/project.json`) is written in Swift: its scripts,
the screens of the game and every other class of it. What a script and a field are, when each
method is called and what the inspector does with a field is said in [Scripting](scripting.md),
and holds here word for word; this page is how it is written in Swift.

The sources are `Scripts/<ProjectName>/src/**/*.swift` — one Swift module, named after the
project, built with two modules of the PandaSDK: `Bamboo` (the game API, scripts and their
fields) and `PandaUI` (the interface of a game).

## A script

```swift
import Bamboo

final class MoveScript: Script {
    @Field var speed: Float = 2
    @Field var lives = 3

    override func start() {
        Logger.info("\(EntityAPI.getName(entity)) starts with \(lives) lives")
    }

    override func update(_ deltaTime: Float) {
        TransformComponentAPI.translate(entity, translation: Vec3(x: speed * deltaTime, y: 0, z: 0))
    }
}
```

- A class that derives from `Script` is a script, and so is a class that derives from another
  script of the project — it has the fields of both. The name of the class is the `name` of the
  script in a world. Nothing registers a class: the build reads the declarations of the sources
  (`class Name: Script`, the base written first) and tells the engine of them.
- `entity` is the entity the script is on.
- The engine makes a script, for an entity that has it: a class needs no initializer, and what
  it prepares it prepares in `start`.
- The methods, all optional: `start()`, `fixedUpdate(_ stepTime: Float)`,
  `update(_ deltaTime: Float)`, `lateUpdate(_ deltaTime: Float)`,
  `beginCollisionTouch(_ other: EntityHandle)`, `endCollisionTouch(_:)`,
  `beginSensorOverlap(_ sensor: EntityHandle)`, `endSensorOverlap(_:)`,
  `onApplicationFocus(_ focused: Bool)`, `onApplicationPause(_ paused: Bool)`, `shutdown()`.
- The scripts of a lower order are called first: `override class var order: Int { 5 }`. The
  order is 0 unless a class says otherwise.

## Fields

`@Field` publishes a property: it appears in the inspector and gets its value from the world.

```swift
@Field var speed: Float = 2                 // a number: Float or Double, Int or Int32
@Field var target = EntityHandle()          // an entity of the world
@Field var skin = TextureHandle()           // an asset: a texture, a material, a mesh, a world, a font
@Field var clip = AudioClipHandle()         // an asset of a kind a module brings
@Field var levels: [WorldHandle] = []       // a list of any of them
@Field var delays: [Float] = []
```

The inspector shows `speed` as Speed and `baseColor` as Base Color. The world is the only source
of the value: the engine writes every field before `start`, and a field the world does not list
is written as zero — the value given here is what the property holds until then. An integer is
kept as 32 bits and a fraction as a `Float`, whichever of the types the property has.

A handle of an asset comes from a field and from nowhere else: it has no initializer from a
number (`handle.id` reads the number — for a log, for a save file). An `EntityHandle` is the id
of an entity and is made from one: `EntityHandle(id: 42)`. `handle.isValid` says whether a
handle names anything.

## The API

The API is the C++ API of [Scripting](scripting.md) and of the headers, in the case of Swift:

| C++ | Swift |
| --- | --- |
| `WorldAPI::findByTag("Player")` | `WorldAPI.findByTag("Player")` |
| `TransformComponentAPI::setPosition(entity, position)` | `TransformComponentAPI.setPosition(entity, pos: position)` |
| `Input::isKeyPressed(Key::SPACE)` | `Input.isKeyPressed(.space)` |
| `Vec3(1, 2, 3)` | `Vec3(x: 1, y: 2, z: 3)` |
| `LOG_INFO("lives: %d", lives)` | `Logger.info("lives: \(lives)")` |
| `std::vector<EntityHandle>` | `[EntityHandle]` |

The first argument of a function has no label and the others have the names of the C++
parameters; an argument that has a default in C++ has it here. A structure is a Swift structure
with the same members, an enumeration a Swift one, a set of flags an `OptionSet`. A parameter
the function writes to is `inout` (`Input.tryGetTouch(0, touch: &touch)`). The modules of the
project add their own API the same way (`CharacterMoverAPI`, `AudioSourceComponentAPI`).

Everything of the API, a script and the interface is called on the main thread: the module
marks it `@MainActor`. A class of the project that calls the API is marked so too.

A job of `Async` is the exception: its work runs on a worker thread and its completion on the
main one. The work is `@Sendable` — it takes what it needs by value and calls nothing of the
engine but the context of its job, `Math` and the log, the few functions the module does not
mark — and what it returns is handed to the completion:

```swift
Async.run(work: { _ in heavy() }, complete: { found in show(found) })
```

A call the engine refuses stops the program with what the engine said, like an index out of
range or a failed `!` does: Swift has no way back from there, and the program is the editor
while the game plays in it. The editor keeps the unsaved edits of the project aside before Play.

## The interface

The interface of a game is views of PandaUI ([The UI of a game](ui.md)), in Swift classes of
the module `PandaUI`. They are written as those of UIKit are, without the prefix: `Label`,
`Button`, `StackView`, `view.alpha`, `button.setTitle("Play", for: .highlighted)`. A script
builds the views and gives the root one to the window:

```swift
import Bamboo
import PandaUI

final class Menu: Script {
    @Field var firstLevel = WorldHandle()

    override func start() {
        let title = Label(text: "Hello")
        title.font = .boldSystemFont(ofSize: 28)
        title.textAlignment = .center
        let play = Button(title: "Play") { [weak self] _ in
            guard let self else { return }
            WorldAPI.load(self.firstLevel)
        }
        let column = StackView(axis: .vertical, spacing: 12, arrangedSubviews: [title, play])
        column.layout.setPadding(24)
        Window.main.rootView = column
    }

    override func shutdown() {
        Window.main.rootView = nil
    }
}
```

A view is an object like any other of Swift: it lives while anything holds it — a property,
the view it is in, the window. A closure the library keeps (the action of a button) is kept
until the library lets it go: capture `self` weakly in one a script gives to its own views.

One the library hands back — a subview, the cell a callback of a list is given, what a press
found — is the object the script made, of the class it made it as: `if let label = cell as?
Label { … }`. One the library made itself (the label inside a button) comes as an object of its
real class too, and as another object of Swift each time; views are compared with `==`, which is
true for the same view either way.

### After UIKit

What is not as in UIKit is a short list, the table of [The UI of a game](ui.md). In Swift it
reads so:

```swift
/// A screen is a view: there are no view controllers.
final class SettingsScreen: ScrollView {
    let volume = Slider()

    override init() {
        super.init()
        // Flexbox in the place of constraints; the padding is the content inset.
        layout.padding = EdgeInsets(top: 24, left: 16, bottom: 24, right: 16)
        layout.gap = 12

        let title = Label(text: "Settings")
        title.layout.margin.bottom = 24 // the custom spacing after one view
        addSubview(title)

        let row = StackView(spacing: 8, arrangedSubviews: [Label(text: "Volume"), volume])
        row.alignment = .center
        volume.layout.flexGrow = 1 // the room that is left; also .width = 120, .percent(50), .auto
        addSubview(row)

        // A closure in the place of a target and a delegate.
        volume.addAction(for: .valueChanged) { [weak self] _ in
            guard let self else { return }
            Logger.info("volume \(self.volume.value)")
        }
        setOnScroll { scroll in
            title.alpha = max(0, 1 - scroll.contentOffset.y / 48)
        }
    }
}
```

Changes are animated as those of a `UIView` are, by a time or by a spring:

```swift
View.animate(withDuration: 0.25) { title.alpha = 0 }
View.animate(springDuration: 0.4, bounce: 0.3) {
    title.transform = AffineTransform(scaleX: 1.2, y: 1.2)
}
```

`View.animate` takes the options of UIKit (`delay:options:`) and a completion; an `Animation` —
`.spring(response: 0.35, bounce: 0.4)`, `.easeOut(duration: 0.2)`,
`.repeatForever(autoreverses: true)` of one — is what a change of one's own style is named by.

### A view of one's own

A view that draws by itself, takes the pointer or the keys itself, or says its own size is a
class derived from `View`:

```swift
import PandaUI

/// A meter: a bar that a press sets.
final class Meter: View {
    var value: Float = 0.5 {
        didSet { setNeedsDisplay() }
    }

    override var intrinsicContentSize: Size {
        Size(160, 12)
    }

    override func draw(_ bounds: Rect) {
        guard let renderer = context?.renderer else { return }
        let radius = bounds.height / 2
        renderer.drawRoundedRect(bounds, cornerRadius: radius, color: Color(white: 1, alpha: 0.15))
        let bar = Rect(x: 0, y: 0, width: bounds.width * value, height: bounds.height)
        renderer.drawRoundedRect(bar, cornerRadius: radius, color: Color(0.25, 0.62, 0.98))
    }

    override func pointerDown(_ event: inout PointerEvent) -> Bool {
        value = min(max(event.location(in: self).x / bounds.width, 0), 1)
        return true
    }
}
```

What each method is for — the drawing, the size, the subviews placed by hand, the pointer — is
said in [The UI of a game](ui.md), "A view of one's own". In Swift:

- The object is the view. It has the properties of the script (`meter.value`), is added to a
  view, laid out and animated as any view, and the library gives the same object back:
  `column.subviews.first as? Meter`. It lives while the script or a view holds it; a `deinit`
  of such a class is written `isolated deinit`.
- A class is derived from any class of the interface, and is that class for the library: it
  draws and behaves as a button, with the methods of the script over those of `Button`. A
  method that is not overridden is the one of the class, and `super` is the rest of the work
  for one that is. The states of a control are overridden as those of a `UIControl`:

  ```swift
  /// A button that sinks a little under a finger.
  final class SinkingButton: Button {
      override var isHighlighted: Bool {
          didSet {
              View.animate(withDuration: 0.1) {
                  transform = isHighlighted ? AffineTransform(scaleX: 0.96, y: 0.96) : .identity
              }
          }
      }
  }
  ```

  A class with initializers of its own overrides the one it is made with:
  `override init() { super.init(title: "Play") }`.
- The views a class holds are placed by its layout, or by hand in `layoutSubviews()`:
  `mark.frame = Rect(x: bounds.width - 14, y: 4, width: 8, height: 8)`.
- The size of a view with views in it starts from what they need, which is what
  `super.intrinsicContentSize` says. `View.noIntrinsicMetric` in a direction leaves it to them.
- `context` is the window the view is in, `nil` while it is in none.
- A method of a class of the script is a call from the library into Swift, a fraction of a
  microsecond each: nothing for the views of a menu, and a reason to draw a thousand moving
  things in one view rather than as a thousand views that each override `update`.

A class that is not a script is plain Swift — a screen built of views, the state of a round —
and the scripts reach each other through such objects: the project is a Swift module like any
other.

## Building

`Scripts/<ProjectName>/CMakeLists.txt` of a project in Swift is three lines:

```cmake
project(MyGame)
find_package(PandaSDK CONFIG REQUIRED)
panda_add_scripts(MyGame LANGUAGE swift)
```

Every `.swift` file under `src/` is built; a file that was added is compiled by the next build.
The build needs the Swift compiler (`swiftc`, Swift 6.2 or newer): Xcode 26 on a Mac, for macOS
and iOS; a toolchain of [swift.org](https://www.swift.org/install/) on Linux and on Windows. An
older compiler is refused by the build with its version named. On Linux what holds Swift is
linked by the `ld.lld` of that toolchain, and an exported game carries the Swift runtime inside
it: it runs on a machine without Swift. The build for Windows is written by the rules of the
toolchain and has not been run on a Windows machine yet.
The modules `Bamboo` and `PandaUI` come with the SDK as sources
and are compiled by the same build, with the compiler of the machine: the first build of a
project takes longer than the next ones. The sources are compiled by `swiftc` itself: a package
of the Swift Package Manager is not taken.

An export builds the same sources into the game ([Exporting a game](export.md)). The compiler
holds them to the oldest system the game runs on, which is not the same for a Mac and for a
phone: what the standard library has only on a newer iOS (`'contains' is only available in iOS
16.0 or newer`) builds for Play on a Mac and is refused when the game is exported for iOS.

A Swift language server (SourceKit-LSP: Zed, VS Code, any editor that runs it) shows the API as
the sources are written: the build writes how they are compiled
(`Scripts/<ProjectName>/cmake-build-debug/swift/compile_commands.json`), and
`.sourcekit-lsp/config.json` at the root of the project names that folder. Build the scripts
once before the editor is asked about them.
