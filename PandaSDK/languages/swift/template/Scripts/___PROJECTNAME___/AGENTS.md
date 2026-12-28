# The scripts of ___PROJECTNAME___: Swift

The scripts of the game are Swift: every `src/**/*.swift`, one module, built with the modules of
the PandaSDK — `Bamboo` (the game API, scripts and their fields) and `PandaUI` (the interface of
the game). How all of it is written in Swift: PandaSDK `docs/reference/languages/swift.md`; when each
method is called and what a field may be: `docs/reference/scripts.md` and `fields.md`.

```swift
import Bamboo

final class MoveScript: Script {
    @Field var speed: Float = 2
    @Field var target = EntityHandle()
    @Field var frames: [TextureHandle] = []

    override func update(_ deltaTime: Float) {
        TransformComponentAPI.translate(entity, translation: Vec3(x: speed * deltaTime, y: 0, z: 0))
    }
}
```

- A class that derives from `Script` — or from another script of the project — is a script: its
  name is the `name` of the script in a world. Nothing registers it: the build lists the classes
  of the sources. A file added to `src/` is compiled by the next build.
- `@Field` publishes a property: the inspector shows it and a world keeps it. A field is a
  number (`Int`, `Float`), a handle (`EntityHandle`, `TextureHandle`, `MaterialHandle`,
  `WorldHandle`, `FontHandle`, `MeshHandle`, a handle of a module such as `AudioClipHandle`) or
  an array of one of them. The world is the only source of its value: the value written here is
  what the field holds until the engine writes it, before `start`.
- `entity` is the entity the script is on. The methods to override: `start`, `fixedUpdate`,
  `update`, `lateUpdate`, `beginCollisionTouch`, `endCollisionTouch`, `beginSensorOverlap`,
  `endSensorOverlap`, `onApplicationFocus`, `onApplicationPause`, `shutdown`; `order` (a class
  property) says which scripts are called first.
- The API has the names of the C++ API in the case of Swift: `Bamboo::WorldAPI::findByTag("Player")`
  is `WorldAPI.findByTag("Player")`, `Key::SPACE` is `.space`. `Logger.info`, `.warning`,
  `.error` write the log of the game.
- The interface of the game is views of `PandaUI`, a library made after UIKit: its classes, their
  names and what they mean are those of UIKit, and a view of one's own is a subclass of `View`.
  The root view is given to the window in `start` and taken back in `shutdown`:
  `Window.main.rootView = view`. PandaSDK `docs/reference/interface.md`.
- A class that is not a script is plain Swift: the project is a Swift module like any other.
- A call the engine refuses, like a failed `!` or an index out of range, stops the program —
  the editor, while the game plays in it.
- `Package.swift` (the root of the project) is what the scripts are built by, and what Xcode or
  an editor with a Swift language server opens the project by. A package the scripts use is added
  there: its code, its libraries and its resources are in the editor and in the exported game.
- `sdk/` next to `src/` is the engine as a Swift package, copied there by the build: it is not
  edited and not committed. Build once before an editor is asked about the API.
