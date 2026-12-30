# Swift

The sources are `Scripts/<ProjectName>/src/**/*.swift`, one module, with `Bamboo` (the game) and
`PandaUI` (the interface).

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

- A class derived from `Script` is a script, its name is the name of the script. Nothing registers it.
- The engine makes the object: prepare in `start`, not in an initializer.
- `override class var order: Int { 5 }`: a lower order is called first, 0 is the usual one.
- The other functions: `fixedUpdate(_ stepTime: Float)`, `lateUpdate(_ deltaTime: Float)`,
  `beginCollisionTouch(_ other: EntityHandle)`, `endCollisionTouch(_:)`,
  `beginSensorOverlap(_ sensor: EntityHandle)`, `endSensorOverlap(_:)`,
  `onApplicationFocus(_ focused: Bool)`, `onApplicationPause(_ paused: Bool)`, `shutdown()`.

## Fields

```swift
@Field var speed: Float = 2                 // a number: Float or Double, Int or Int32
@Field var target = EntityHandle()          // an entity of the world
@Field var skin = TextureHandle()           // an asset: a texture, a material, a mesh, a world, a font
@Field var clip = AudioClipHandle()         // an asset of a kind a module brings
@Field var levels: [WorldHandle] = []       // a list of any of them
@Field var delays: [Float] = []
```

The value comes from the world before `start`; the one in the code lasts only until then.
`handle.isValid` asks whether a handle names anything, `handle.id` is its number.

## The API

| C++ | Swift |
|---|---|
| `WorldAPI::findByTag("Player")` | `WorldAPI.findByTag("Player")` |
| `TransformComponentAPI::setPosition(e, p)` | `TransformComponentAPI.setPosition(e, pos: p)` |
| `Input::isKeyPressed(Key::SPACE)` | `Input.isKeyPressed(.space)` |
| `EntityAPI::getScript<Coin>(e)` | `EntityAPI.getScript(e, Coin.self)` |
| `Vec3(1, 2, 3)` | `Vec3(x: 1, y: 2, z: 3)` |
| `LOG_INFO("%d", lives)` | `Logger.info("\(lives)")` |
| `std::vector<EntityHandle>` | `[EntityHandle]` |

- **Names** are those of C++. The first argument has no label, the others have the names of the C++
  parameters, and the defaults are there.
- **A parameter the function writes to** is `inout`: `Input.tryGetTouch(0, touch: &touch)`.
- **Another script** is a `Coin?`. Ask by its class, a class it derives from, or a protocol:
  `(any Breakable).self`.
- **A refused call** stops the program, as a failed `!` does. The editor saves your edits aside before
  Play.
- **Threads.** The API is `@MainActor`; mark your classes that call it. Heavy work goes to another
  thread:

```swift
Async.run(work: { _ in heavy() }, complete: { found in show(found) })
```

## Interface

Written as in UIKit, without the prefix. What the views are: [Interface](../interface.md).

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

- A view is an object: it lives while something holds it. Capture `self` weakly in its closures.
- There are no view controllers: a screen is a view. Flexbox stands in the place of constraints, a
  closure in the place of a target or a delegate:

```swift
let row = StackView(spacing: 8, arrangedSubviews: [Label(text: "Volume"), volume])
volume.layout.flexGrow = 1 // the room that is left; also .width = 120, .percent(50), .auto
volume.addAction(for: .valueChanged) { _ in Logger.info("volume changed") }

View.animate(withDuration: 0.25) { row.alpha = 0 }
View.animate(springDuration: 0.4, bounce: 0.3) { row.transform = .identity }
```

## A view of your own

A class derived from `View`, or from any other class of the interface.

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

- What you do not override is the method of the class; `super` does the rest of the work.
- `isHighlighted` of a control is overridden with `didSet`, as in UIKit.
- Views inside are placed by the layout or by hand in `layoutSubviews()`.
- A `deinit` is written `isolated deinit`.

## Building

The project is a Swift package. On a Mac an Xcode project stands next to it and builds the same package.

| File | |
|---|---|
| `Package.swift` | the package: add others here |
| `Package.resolved` | their versions, written by the build: commit it |
| `<ProjectName>.xcodeproj` | the scheme **Scripts** makes what the editor loads, **Game** the application |
| `Export/Game/` | the `main.swift` and the icon of the game |

The editor comes first: when it opens the project it makes `.Panda/sdk`, the link to the engine both builds
need. The scripts you build in Xcode are in the editor when you come back to it, or after Stop while the
game plays. **Game** also takes the data the editor cooked last: export once before you run it from Xcode.

A package is added as in any `Package.swift`, with two lines. Its code, libraries and resources are then in
the editor and in the game.

```swift
// in the dependencies of the package
.package(url: "https://github.com/apple/swift-collections", from: "1.1.0"),
// in the dependencies of the target
.product(name: "Collections", package: "swift-collections"),
```

- Swift 6.2 or newer: Xcode 26 on a Mac, a toolchain of
  [swift.org](https://www.swift.org/install/) on Linux and Windows. The Windows build has not been run
  on a Windows machine yet.
- On macOS, iOS and Linux the player of an exported game installs nothing.
- On Linux a package finds the files it brings (`Bundle.module`) in the exported game alone. In the editor
  Swift looks for them beside the editor itself, and Play stops the editor.
- For iOS the compiler holds you to the oldest system the game runs on: a function newer than that is
  refused at export.
- An asset catalog (`.xcassets`) of a package is compiled by Xcode alone, so the editor has none: give the
  pictures as files.
