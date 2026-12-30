// The scripts of a game written in Swift: the class a script derives from, the fields it
// publishes, and how the engine is told of both — what Script, PANDA_FIELD and REGISTER_SCRIPT
// are for a project in C++ (docs/reference/scripts.md and fields.md say what a script and
// a field are; that holds here word for word).
//
//     import Bamboo
//
//     final class Rotator: Script {
//         @Field var speed: Float = 90
//         @Field var target = EntityHandle()
//         @Field var frames: [TextureHandle] = []
//
//         override func update(_ deltaTime: Float) {
//             TransformComponentAPI.rotateEuler(entity, degrees: Vec3(x: 0, y: speed * deltaTime, z: 0))
//         }
//     }
//
// A class of the sources of a project that derives from Script is a script of the project: the
// build of the project lists them (languages/swift) and the engine learns of them when it takes
// the library.

internal import CBamboo

/// A script on an entity. The frame calls, in this order: `fixedUpdate` before every physics
/// step (zero, one or several times a frame, always with the same step — the place for forces,
/// impulses and everything that drives the physics), then `update` and `lateUpdate` once a frame
/// with the frame time (the place for input, cameras and everything that is drawn).
/// `onApplicationFocus(false)` — the game lost the input; `onApplicationPause` — the game is
/// suspended and resumed. Every method is optional.
@MainActor
open class Script {
    /// The entity the script is on.
    public internal(set) var entity = EntityHandle()

    /// The fields the instance publishes, in the order the class was registered with.
    fileprivate var published: [PublishedField] = []

    /// A script is made by the engine, for an entity that has it: a class needs no initializer of
    /// its own, and what it prepares it prepares in `start`.
    public required init() {}

    /// The scripts of a lower order are called first.
    open class var order: Int {
        0
    }

    open func start() {}
    open func fixedUpdate(_ stepTime: Float) {}
    open func update(_ deltaTime: Float) {}
    open func lateUpdate(_ deltaTime: Float) {}
    open func beginCollisionTouch(_ other: EntityHandle) {}
    open func endCollisionTouch(_ other: EntityHandle) {}
    open func beginSensorOverlap(_ sensor: EntityHandle) {}
    open func endSensorOverlap(_ sensor: EntityHandle) {}
    open func onApplicationFocus(_ focused: Bool) {}
    open func onApplicationPause(_ paused: Bool) {}
    /// The script is no more: its entity is destroyed, or the world is left.
    open func shutdown() {}
}

// MARK: - Fields

/// A field of a script that the inspector shows and a world keeps: `@Field var speed: Float = 90`.
/// A field is one value — a number (`Int32` or `Int`, `Float` or `Double`) or a handle: an entity
/// of the world, a texture, a material, a mesh, a world, a font, an asset of a kind a module
/// brings (`AudioClipHandle`) — or an array of them.
///
/// The world is the only source of the value of a field: the engine writes it before `start`,
/// and a field the world does not list is written as zero — the value given here is what the
/// field holds until then.
@propertyWrapper
public struct Field<Value> {
    fileprivate let storage: FieldStorage<Value>

    public var wrappedValue: Value {
        get { storage.value }
        nonmutating set { storage.value = newValue }
    }

    /// A number.
    public init(wrappedValue: Value) where Value: FieldNumber {
        storage = FieldStorage(wrappedValue, type: Value._fieldType, list: false, kind: nil) { values, count in
            count > 0 ? Value(_fieldItem: values) : nil
        }
    }

    /// Any number of numbers, in their order.
    public init<Item: FieldNumber>(wrappedValue: Value) where Value == [Item] {
        storage = FieldStorage(wrappedValue, type: Item._fieldType, list: true, kind: nil) { values, count in
            (0..<count).map { Item(_fieldItem: values + $0 * fieldItemSize) }
        }
    }

    /// A handle: what the field names is chosen in the inspector.
    public init(wrappedValue: Value) where Value: Handle {
        let (type, kind) = fieldType(of: Value.self)
        storage = FieldStorage(wrappedValue, type: type, list: false, kind: kind) { values, count in
            count > 0 ? Value(_bridging: values.loadUnaligned(as: UInt32.self)) : nil
        }
    }

    /// Any number of handles of one type, in their order.
    public init<Item: Handle>(wrappedValue: Value) where Value == [Item] {
        let (type, kind) = fieldType(of: Item.self)
        storage = FieldStorage(wrappedValue, type: type, list: true, kind: kind) { values, count in
            (0..<count).map { Item(_bridging: values.loadUnaligned(fromByteOffset: $0 * fieldItemSize, as: UInt32.self)) }
        }
    }
}

/// A number a field may hold. The engine keeps an integer as 32 bits and a fraction as a
/// `Float`: `Int` and `Double` are given the same values, in the type Swift infers for a literal.
public protocol FieldNumber {
    /// For the sources of the module: the type of a field of this number, as worlds write it.
    static var _fieldType: Int32 { get }
    /// For the sources of the module: the number of the four bytes the engine sent.
    init(_fieldItem: UnsafeRawPointer)
}

extension Int32: FieldNumber {
    public static var _fieldType: Int32 { BB_SCRIPT_FIELD_INTEGER }

    public init(_fieldItem item: UnsafeRawPointer) {
        self = item.loadUnaligned(as: Int32.self)
    }
}

extension Int: FieldNumber {
    public static var _fieldType: Int32 { BB_SCRIPT_FIELD_INTEGER }

    public init(_fieldItem item: UnsafeRawPointer) {
        self = Int(item.loadUnaligned(as: Int32.self))
    }
}

extension Float: FieldNumber {
    public static var _fieldType: Int32 { BB_SCRIPT_FIELD_FLOAT }

    public init(_fieldItem item: UnsafeRawPointer) {
        self = item.loadUnaligned(as: Float.self)
    }
}

extension Double: FieldNumber {
    public static var _fieldType: Int32 { BB_SCRIPT_FIELD_FLOAT }

    public init(_fieldItem item: UnsafeRawPointer) {
        self = Double(item.loadUnaligned(as: Float.self))
    }
}

/// A value of a field crosses to the script as four bytes.
private let fieldItemSize = 4

/// The type of a field that holds a handle of the type, and the kind of its assets when the
/// handle is of a kind a module brings; no type — the handle is of nothing a field can name.
private func fieldType<Item: Handle>(of handle: Item.Type) -> (type: Int32?, kind: String?) {
    if let kind = Item._constants["ASSET_KIND"] {
        return (BB_SCRIPT_FIELD_ASSET, kind)
    }
    let types: [ObjectIdentifier: Int32] = [
        ObjectIdentifier(EntityHandle.self): BB_SCRIPT_FIELD_ENTITY,
        ObjectIdentifier(TextureHandle.self): BB_SCRIPT_FIELD_TEXTURE,
        ObjectIdentifier(MaterialHandle.self): BB_SCRIPT_FIELD_MATERIAL,
        ObjectIdentifier(WorldHandle.self): BB_SCRIPT_FIELD_WORLD,
        ObjectIdentifier(FontHandle.self): BB_SCRIPT_FIELD_FONT,
        ObjectIdentifier(MeshHandle.self): BB_SCRIPT_FIELD_MESH,
    ]
    return (types[ObjectIdentifier(handle)], nil)
}

/// What the module knows of a field whatever its type is.
internal class PublishedField {
    let type: Int32? // none: a value of this type cannot be a field
    let list: Bool
    let kind: String?

    init(type: Int32?, list: Bool, kind: String?) {
        self.type = type
        self.list = list
        self.kind = kind
    }

    /// The values the world holds for the field: `count` items of four bytes.
    func assign(_ values: UnsafeRawPointer, _ count: Int) {}
}

/// The value of a field. A class: the wrapper of the property and the list of the fields of
/// its script hold the same one, so the engine writes what the script reads.
internal final class FieldStorage<Value>: PublishedField {
    var value: Value
    private let read: (UnsafeRawPointer, Int) -> Value?

    init(_ value: Value, type: Int32?, list: Bool, kind: String?, read: @escaping (UnsafeRawPointer, Int) -> Value?) {
        self.value = value
        self.read = read
        super.init(type: type, list: list, kind: kind)
    }

    override func assign(_ values: UnsafeRawPointer, _ count: Int) {
        if let value = read(values, count) {
            self.value = value
        }
    }
}

/// How the fields of an instance are found: the wrappers among its stored properties.
private protocol PublishedProperty {
    var published: PublishedField { get }
}

extension Field: PublishedProperty {
    fileprivate var published: PublishedField {
        storage
    }
}

/// The published fields of a script with their names, those of a base class first.
@MainActor
private func publishedFields(of script: Script) -> [(name: String, field: PublishedField)] {
    var mirrors: [Mirror] = []
    var mirror: Mirror? = Mirror(reflecting: script)
    while let current = mirror {
        mirrors.append(current)
        mirror = current.superclassMirror
    }
    var fields: [(name: String, field: PublishedField)] = []
    for mirror in mirrors.reversed() {
        for child in mirror.children {
            // The wrapper of `@Field var speed` is the stored property `_speed`.
            guard let property = child.value as? any PublishedProperty, let label = child.label, label.hasPrefix("_") else {
                continue
            }
            let name = String(label.dropFirst())
            if property.published.type != nil {
                fields.append((name, property.published))
            } else {
                Logger.error("\(type(of: script)).\(name): a handle of this type cannot be a field of a script — the field is not published.")
            }
        }
    }
    return fields
}

// MARK: - The script of another entity

extension EntityAPI {
    /// The script of a class on an entity, and nil when the entity has none — what
    /// `EntityAPI::getScript<T>` is in C++:
    ///
    ///     if let coin = EntityAPI.getScript(sensor, Coin.self) { coin.take() }
    ///
    /// The type is the class of the script, a class it derives from, or a protocol it conforms
    /// to: `(any Breakable).self`. Of several scripts that fit, any one is returned. The script
    /// ends with its entity: ask again rather than keep what was returned.
    @MainActor
    public static func getScript<Kind>(_ handle: EntityHandle, _ type: Kind.Type = Kind.self) -> Kind? {
        _ = Runtime.verified
        var index = 0
        // The scripts of a project are of this module: each is an object of a class of Script.
        while let instance = bamboo_script_at(handle.bridged, index) {
            if let script = Unmanaged<Script>.fromOpaque(instance).takeUnretainedValue() as? Kind {
                return script
            }
            index += 1
        }
        return nil
    }
}

// MARK: - Registration

extension Script {
    /// Tells the engine of a class of scripts: worlds name it by the name of the class. Called by
    /// what the build of a project writes for its sources — a class that derives from Script is
    /// registered without a line of its own.
    public static func register<Class: Script>(_ type: Class.Type) {
        let name = String(describing: type)
        // An instance that is never on an entity says which fields the class publishes.
        let fields = publishedFields(of: type.init())
        // The names as C reads them, for the time of the call: the library copies them.
        var texts: [UnsafeMutablePointer<CChar>] = []
        defer { texts.forEach { $0.deallocate() } }
        func text(_ string: String) -> UnsafePointer<CChar> {
            let bytes = string.utf8CString
            let copy = UnsafeMutablePointer<CChar>.allocate(capacity: bytes.count)
            bytes.withUnsafeBufferPointer { copy.initialize(from: $0.baseAddress!, count: bytes.count) }
            texts.append(copy)
            return UnsafePointer(copy)
        }
        let described = fields.map { field in
            BBScriptField(name: text(field.name), type: field.field.type!, list: field.field.list, kind: field.field.kind.map(text))
        }
        let registered = RegisteredClass { type.init() }
        described.withUnsafeBufferPointer { described in
            var scriptClass = BBScriptClass(
                name: text(name),
                order: Int32(clamping: type.order),
                fields: described.baseAddress,
                field_count: described.count,
                context: Unmanaged.passRetained(registered).toOpaque(), // kept as long as the library is loaded
                create: createScript,
                destroy: destroyScript,
                assign: assignScriptField,
                methods: scriptMethods
            )
            bamboo_script_class_register(&scriptClass)
        }
        Runtime.check()
    }
}

/// What `create` is given of a class: how its instance is made.
private final class RegisteredClass {
    let make: @MainActor () -> Script

    init(make: @escaping @MainActor () -> Script) {
        self.make = make
    }
}

/// The script behind the `self` the engine holds. The engine calls a script on the main thread.
private func script(_ instance: UnsafeMutableRawPointer?, _ body: @MainActor (Script) -> Void) {
    guard let instance else {
        return
    }
    // The address as a number: a pointer does not cross into the isolation of the main actor.
    let address = UInt(bitPattern: instance)
    MainActor.assumeIsolated {
        body(Unmanaged<Script>.fromOpaque(UnsafeRawPointer(bitPattern: address)!).takeUnretainedValue())
    }
}

private let createScript: @convention(c) (UnsafeMutableRawPointer?, BBEntityHandle) -> UnsafeMutableRawPointer? = { context, entity in
    guard let context else {
        return nil
    }
    let address = UInt(bitPattern: context)
    let instance = MainActor.assumeIsolated { () -> UInt in
        let registered = Unmanaged<RegisteredClass>.fromOpaque(UnsafeRawPointer(bitPattern: address)!).takeUnretainedValue()
        let script = registered.make()
        script.entity = EntityHandle(bridging: entity)
        script.published = publishedFields(of: script).map(\.field)
        return UInt(bitPattern: Unmanaged.passRetained(script).toOpaque())
    }
    return UnsafeMutableRawPointer(bitPattern: instance)
}

private let destroyScript: @convention(c) (UnsafeMutableRawPointer?) -> Void = { instance in
    if let instance {
        Unmanaged<Script>.fromOpaque(instance).release()
    }
}

private let assignScriptField: @convention(c) (UnsafeMutableRawPointer?, UInt32, UnsafeRawPointer?, UInt32) -> Void = { instance, field, values, count in
    let address = UInt(bitPattern: values)
    script(instance) { script in
        let index = Int(field)
        guard index < script.published.count else {
            return
        }
        // A list without items may come without an address: there is nothing to read then.
        let empty: [UInt32] = [0]
        empty.withUnsafeBytes { nothing in
            let values = UnsafeRawPointer(bitPattern: address) ?? nothing.baseAddress!
            script.published[index].assign(values, address == 0 ? 0 : Int(count))
        }
    }
}

private let scriptMethods = BBScriptMethods(
    start: { instance in script(instance) { $0.start() } },
    fixed_update: { instance, stepTime in script(instance) { $0.fixedUpdate(stepTime) } },
    update: { instance, deltaTime in script(instance) { $0.update(deltaTime) } },
    late_update: { instance, deltaTime in script(instance) { $0.lateUpdate(deltaTime) } },
    begin_collision_touch: { instance, other in script(instance) { $0.beginCollisionTouch(EntityHandle(bridging: other)) } },
    end_collision_touch: { instance, other in script(instance) { $0.endCollisionTouch(EntityHandle(bridging: other)) } },
    begin_sensor_overlap: { instance, sensor in script(instance) { $0.beginSensorOverlap(EntityHandle(bridging: sensor)) } },
    end_sensor_overlap: { instance, sensor in script(instance) { $0.endSensorOverlap(EntityHandle(bridging: sensor)) } },
    on_application_focus: { instance, focused in script(instance) { $0.onApplicationFocus(focused) } },
    on_application_pause: { instance, paused in script(instance) { $0.onApplicationPause(paused) } },
    shutdown: { instance in script(instance) { $0.shutdown() } }
)
