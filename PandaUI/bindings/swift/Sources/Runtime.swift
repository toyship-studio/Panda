internal import CPandaUI

// What the generated sources (PandaUI.swift) are made of: the check of a call, the texts and the
// closures that cross the border of the C ABI.

/// A closure the library calls: held while the library keeps the callback, or for the time of
/// the call that runs it.
internal final class Kept<Body>: @unchecked Sendable {
    let body: Body

    init(_ body: Body) {
        self.body = body
    }
}

internal enum Runtime {
    /// The library the module is linked with was made from the description of the API these
    /// sources were. Checked once, before the first object is made.
    static let verified: Bool = {
        let library = String(cString: pandaui_api_signature())
        guard pandaui_abi_version() == Generated.abiVersion, library == Generated.apiSignature else {
            fatalError("""
                PandaUI: the Swift module and the library it is linked with were made from different \
                descriptions of the API (the module: \(Generated.abiVersion) \(Generated.apiSignature), \
                the library: \(pandaui_abi_version()) \(library)). Build both from the same sources.
                """)
        }
        return true
    }()

    /// Stops the program with what the library said, when the last call failed: a failure of a
    /// call made by these sources is a mistake of the program, not a state to go on from.
    static func check() {
        var message = PUString()
        let code = pandaui_error_take(&message)
        if code != 0 {
            fail(code, message)
        }
    }

    static func fail(_ code: PUError, _ message: PUString) -> Never {
        var text = "error \(code)"
        if let bytes = message.bytes {
            text = String(decoding: UnsafeRawBufferPointer(start: bytes, count: message.length), as: UTF8.self)
            pandaui_string_release(message)
        }
        fatalError("PandaUI: \(text)")
    }

    /// A reference a call returned for the caller to own: there, or the call failed.
    static func owned(_ handle: OpaquePointer?) -> OpaquePointer {
        guard let handle else {
            var message = PUString()
            fail(pandaui_error_take(&message), message)
        }
        return handle
    }

    /// The text of a string a call returned; the string is released.
    static func text(taking string: PUString) -> String {
        guard let bytes = string.bytes else {
            var message = PUString()
            fail(pandaui_error_take(&message), message)
        }
        defer { pandaui_string_release(string) }
        return String(decoding: UnsafeRawBufferPointer(start: bytes, count: string.length), as: UTF8.self)
    }

    /// The bytes of a text and their count, for the time of a call.
    static func withText<Result>(_ text: String, _ body: (UnsafePointer<CChar>?, Int) -> Result) -> Result {
        var text = text
        return text.withUTF8 { buffer in
            buffer.withMemoryRebound(to: CChar.self) { body($0.baseAddress, $0.count) }
        }
    }

    /// A case of an enum for the number the library gave.
    static func enumeration<Enum: RawRepresentable>(_ rawValue: Enum.RawValue) -> Enum {
        guard let value = Enum(rawValue: rawValue) else {
            fatalError("PandaUI: \(rawValue) is no value of \(Enum.self)")
        }
        return value
    }

    /// The context of a callback the library keeps: the closure, held until `release` is called.
    static func keep<Body>(_ body: Body) -> UnsafeMutableRawPointer {
        Unmanaged.passRetained(Kept(body)).toOpaque()
    }

    /// The `release` of every callback the library keeps.
    static let release: @convention(c) (UnsafeMutableRawPointer?) -> Void = { context in
        if let context {
            Unmanaged<AnyObject>.fromOpaque(context).release()
        }
    }
}
