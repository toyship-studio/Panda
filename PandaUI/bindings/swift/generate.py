#!/usr/bin/env python3
"""Writes the Swift module of a library from the description of its API.

    generate.py --description PandaUI.api.json --output <dir>/PandaUI.swift

The output is one Swift 6 source: a class per class of the library, a structure per plain
structure, an enum per enum, a function per function — each a call of the C ABI (the module
CPandaUI). It is compiled with the sources written by hand next to this file (Sources/): the
runtime the generated code stands on and the conveniences only Swift has.

Reads the description only (bindings/api/extract.py writes it): no header of the library, no
Clang. What is Swift's own is decided here: the names (README, "Swift"), the labels of the
arguments, the default values, which callback is a trailing closure. Only the Python standard
library is needed.
"""

import argparse
import json
import os
import sys

SUPPORTED_FORMAT = 1

# The type a number of the C ABI has in Swift, by its kind.
C_NUMBERS = {
    "bool": "Bool",
    "int8": "Int8",
    "uint8": "UInt8",
    "int16": "Int16",
    "uint16": "UInt16",
    "int32": "Int32",
    "uint32": "UInt32",
    "int64": "Int64",
    "uint64": "UInt64",
    "float32": "Float",
    "float64": "Double",
}

KEYWORDS = {
    "associatedtype", "class", "deinit", "enum", "extension", "fileprivate", "func", "import", "init", "inout",
    "internal", "let", "open", "operator", "private", "precedencegroup", "protocol", "public", "rethrows", "static",
    "struct", "subscript", "typealias", "var", "break", "case", "catch", "continue", "default", "defer", "do", "else",
    "fallthrough", "for", "guard", "if", "in", "repeat", "return", "throw", "switch", "where", "while", "Any", "as",
    "await", "false", "is", "nil", "self", "Self", "super", "throws", "true", "try",
}


def stop(message):
    sys.exit("bindings/swift/generate.py: " + message)


def escape(name):
    return "`%s`" % name if name in KEYWORDS else name


def lower_camel(name):
    """IBeam -> iBeam, ResizeEW -> resizeEW, URLField -> urlField: a case of an enum in Swift."""
    run = 0
    while run < len(name) and name[run].isupper():
        run += 1
    if run == 0:
        return name
    if run == len(name):
        return name.lower()
    if run == 1:
        return name[0].lower() + name[1:]
    return name[: run - 1].lower() + name[run - 1 :]


def doc(text, indent=""):
    return ["%s/// %s" % (indent, line) if line else "%s///" % indent for line in text.split("\n")] if text else []


def is_integer(kind):
    return kind in C_NUMBERS and kind not in ("bool", "float32", "float64")


class Generator:
    def __init__(self, described):
        if described.get("format") != SUPPORTED_FORMAT:
            stop("the description has the format %r, this generator reads the format %d" % (described.get("format"), SUPPORTED_FORMAT))
        self.d = described
        self.abi = described["abi"]
        self.enums = {enum["name"]: enum for enum in described["enums"]}
        self.structs = {struct["name"]: struct for struct in described["structs"]}
        self.classes = {entry["name"]: entry for entry in described["classes"]}
        self.callbacks = {callback["cName"]: callback for callback in described["callbacks"]}

    # ---------------------------------------------------------------- what the description says

    def root(self, name):
        entry = self.classes[name]
        while entry["base"]:
            entry = self.classes[entry["base"]]
        return entry

    def ancestors(self, name):
        result, entry = [], self.classes[name]
        while entry["base"]:
            entry = self.classes[entry["base"]]
            result.append(entry)
        return result

    # ---------------------------------------------------------------- types

    def swift_type(self, described, where):
        kind = described["kind"]
        if kind == "void":
            return "Void"
        if kind in ("bool", "float32", "float64"):
            return C_NUMBERS[kind]
        if kind in C_NUMBERS:
            return "Int"
        if kind == "string":
            return "String"
        if kind in ("enum", "struct"):
            return described["name"]
        if kind == "object":
            return described["class"] + ("?" if described["nullable"] else "")
        if kind == "value":
            return described["class"]
        if kind == "callback":
            callback = self.callbacks[described["name"]]
            closure = self.closure_type(callback, where)
            return closure if callback["lifetime"] == "scoped" else "(%s)?" % closure
        stop("%s: a value of the kind '%s' has no form in Swift here" % (where, kind))

    def closure_type(self, callback, where):
        parameters = ", ".join(self.swift_type(p["type"], where) for p in callback["parameters"])
        return "@MainActor (%s) -> Void" % parameters

    def to_c(self, described, name, where):
        """The expression that passes a Swift value to a function of the C ABI."""
        kind = described["kind"]
        if kind in ("bool", "float32", "float64"):
            return name
        if kind in C_NUMBERS:
            return "%s(clamping: %s)" % (C_NUMBERS[kind], name)
        if kind == "enum":
            return "%s.rawValue" % name
        if kind == "struct":
            return "%s.bridged" % name
        if kind == "object":
            return "%s?.handle" % name if described["nullable"] else "%s.handle" % name
        if kind == "value":
            return "%s.handle" % name
        stop("%s: a parameter of the kind '%s' has no form in Swift here" % (where, kind))

    def from_c(self, described, expression, where):
        """The expression that makes a Swift value of what the C ABI gave (a field, an argument)."""
        kind = described["kind"]
        if kind in ("bool", "float32", "float64"):
            return expression
        if kind in C_NUMBERS:
            return "Int(clamping: %s)" % expression
        if kind == "enum":
            enum = self.enums[described["name"]]
            if enum["flags"] or enum["open"]:
                return "%s(rawValue: %s)" % (enum["name"], expression)
            return "Runtime.enumeration(%s)" % expression
        if kind == "struct":
            return "%s(bridging: %s)" % (described["name"], expression)
        stop("%s: a value of the kind '%s' has no form in Swift here" % (where, kind))

    def default(self, parameter, where):
        """The default value of a parameter, as Swift writes it; None — the argument is required."""
        default, described = parameter.get("default"), parameter["type"]
        kind = described["kind"]
        if not default or default["kind"] == "expression":
            return None
        if default["kind"] == "bool":
            return "true" if default["value"] else "false"
        if default["kind"] == "number":
            return repr(float(default["value"])) if kind in ("float32", "float64") else str(int(default["value"]))
        if default["kind"] == "case":
            return "." + escape(lower_camel(default["name"]))
        if default["kind"] == "empty":
            if kind == "callback":
                return "nil" if self.callbacks[described["name"]]["lifetime"] == "retained" else None
            if kind == "string":
                return "\"\""
            if kind in ("struct", "value"):
                return "%s()" % (described.get("name") or described["class"])
            if kind == "object" and described["nullable"]:
                return "nil"
            return None
        stop("%s: a default value of the kind '%s' is not known to this generator" % (where, default["kind"]))

    # ---------------------------------------------------------------- names

    @staticmethod
    def property_name(found):
        """getRotation -> rotation, isHidden -> isHidden, clipsToBounds -> clipsToBounds."""
        name = found["getter"]["cpp"]["name"]
        if name.startswith("get") and len(name) > 3 and name[3].isupper():
            name = name[3].lower() + name[4:]
        return name

    def labels(self, operation, kind):
        """The argument label of every parameter: None — the argument is written without one.

        A constructor and a static function name every argument, but the one the function is
        named after (`.scale(0.8)`). In a method and a function the first argument is the object
        of the call when it is a view, or the only thing the call is given besides its closures
        (`addSubview(view)`, `animate(animation) { … }`); a flag says what it is unless the
        function sets it (`setHidden(true)`)."""
        parameters = operation["parameters"]
        names = [parameter["name"] for parameter in parameters]
        if not parameters:
            return []
        if kind in ("constructor", "static"):
            return [None if kind == "static" and index == 0 and name == operation["name"] else name for index, name in enumerate(names)]
        first = parameters[0]["type"]
        others_are_closures = all(p["type"]["kind"] == "callback" for p in parameters[1:])
        unlabeled = first["kind"] == "object"
        if not unlabeled and others_are_closures:
            unlabeled = first["kind"] != "bool" or operation["name"].startswith("set")
        return [None if unlabeled else names[0]] + names[1:]

    def signature(self, operation, kind, where):
        """`(_ view: View, index: Int)` and the key two declarations that Swift takes for one share."""
        parts, key = [], []
        for parameter, label in zip(operation["parameters"], self.labels(operation, kind)):
            name = escape(parameter["name"])
            swift_type = self.swift_type(parameter["type"], where)
            written = "%s: %s" % (name, swift_type) if label == parameter["name"] else "%s %s: %s" % (escape(label) if label else "_", name, swift_type)
            default = self.default(parameter, where)
            parts.append(written + (" = " + default if default else ""))
            key.append("%s:%s" % (label or "_", swift_type))
        return "(%s)" % ", ".join(parts), ",".join(key)

    # ---------------------------------------------------------------- a call

    def call(self, operation, receiver, names, where):
        """The lines of the body of a function that makes one call of the C ABI and returns its
        result. `names` gives the Swift name each parameter of the operation has."""
        lines, arguments, layers = [], [], []
        if receiver:
            arguments.append(receiver)
        for parameter in operation["parameters"]:
            described, name = parameter["type"], names[parameter["name"]]
            kind = described["kind"]
            if kind == "string":
                plain = name.strip("`")
                layers.append("Runtime.withText(%s) { %sBytes, %sCount in %%s }" % (name, plain, plain))
                arguments.extend(["%sBytes" % plain, "%sCount" % plain])
            elif kind == "callback":
                callback = self.callbacks[described["name"]]
                plain = name.strip("`")
                if callback["lifetime"] == "retained":
                    lines.append("let %sBridged = %s(%s)" % (plain, self.keeper(callback), name))
                else:
                    layers.append("%s(%s) { %sBridged in %%s }" % (self.lender(callback), name, plain))
                arguments.append("%sBridged" % plain)
            else:
                arguments.append(self.to_c(described, name, where))
        expression = "%s(%s)" % (operation["cName"], ", ".join(arguments))
        for layer in reversed(layers):
            expression = layer % expression
        lines.extend(self.result(operation["returns"], expression, where))
        return lines

    def result(self, described, expression, where):
        kind = described["kind"]
        if kind == "void":
            return [expression, "Runtime.check()"]
        if kind == "string":
            return ["return Runtime.text(taking: %s)" % expression]
        if kind == "object" and not described["nullable"]:
            return ["return %s.taking(Runtime.owned(%s))" % (described["class"], expression)]
        if kind == "object":
            return ["let result = %s" % expression, "Runtime.check()", "return result.map { %s.taking($0) }" % described["class"]]
        if kind == "value":
            return ["return %s(owning: Runtime.owned(%s))" % (described["class"], expression)]
        return ["let result = %s" % expression, "Runtime.check()", "return %s" % self.from_c(described, "result", where)]

    @staticmethod
    def keeper(callback):
        return "kept" + callback["cName"]

    @staticmethod
    def lender(callback):
        return "with" + callback["cName"]

    # ---------------------------------------------------------------- the parts of the file

    def emit_enum(self, out, enum):
        raw = C_NUMBERS[enum["underlying"]]
        out.extend(doc(enum["doc"]))
        if enum["flags"] or enum["open"]:
            protocols = "OptionSet, Hashable, Sendable" if enum["flags"] else "RawRepresentable, Hashable, Sendable"
            out.append("public struct %s: %s {" % (enum["name"], protocols))
            out.append("    public let rawValue: %s" % raw)
            out.append("")
            out.append("    public init(rawValue: %s) {" % raw)
            out.append("        self.rawValue = rawValue")
            out.append("    }")
            out.append("")
            for case in enum["cases"]:
                out.extend(doc(case["doc"], "    "))
                name = escape(lower_camel(case["name"]))
                if enum["flags"] and case["value"] == 0:
                    out.append("    public static let %s: %s = []" % (name, enum["name"]))
                else:
                    out.append("    public static let %s = %s(rawValue: %d)" % (name, enum["name"], case["value"]))
        else:
            out.append("public enum %s: %s, Hashable, Sendable {" % (enum["name"], raw))
            for case in enum["cases"]:
                out.extend(doc(case["doc"], "    "))
                out.append("    case %s = %d" % (escape(lower_camel(case["name"])), case["value"]))
        out.append("}")
        out.append("")

    def emit_struct(self, out, struct):
        where = struct["name"]
        if any(field["name"] == "bridged" for field in struct["fields"]):
            stop("%s: the field 'bridged' has the name this generator gives the structure of the C ABI" % where)
        out.extend(doc(struct["doc"]))
        out.append("public struct %s: Hashable, Sendable {" % struct["name"])
        for field in struct["fields"]:
            out.extend(doc(field["doc"], "    "))
            out.append("    public var %s: %s" % (escape(field["name"]), self.swift_type(field["type"], where)))
        out.append("")
        out.append("    /// As the library makes it when nothing is said.")
        out.append("    public init() {")
        out.append("        self.init(bridging: %s())" % struct["default"])
        out.append("        Runtime.check()")
        out.append("    }")
        out.append("")
        parameters = ", ".join("%s: %s" % (escape(f["name"]), self.swift_type(f["type"], where)) for f in struct["fields"])
        out.append("    public init(%s) {" % parameters)
        for field in struct["fields"]:
            out.append("        self.%s = %s" % (escape(field["name"]), escape(field["name"])))
        out.append("    }")
        out.append("")
        out.append("    internal init(bridging bridged: %s) {" % struct["cName"])
        for field in struct["fields"]:
            out.append("        self.%s = %s" % (escape(field["name"]), self.from_c(field["type"], "bridged.%s" % escape(field["name"]), where)))
        out.append("    }")
        out.append("")
        out.append("    internal var bridged: %s {" % struct["cName"])
        fields = ", ".join("%s: %s" % (escape(f["name"]), self.to_c(f["type"], escape(f["name"]), where)) for f in struct["fields"])
        out.append("        %s(%s)" % (struct["cName"], fields))
        out.append("    }")
        out.append("}")
        out.append("")

    def emit_callback(self, out, callback):
        """The functions that make the callback of the C ABI from a closure."""
        where = callback["cName"]
        closure = self.closure_type(callback, where)
        names = ["context"] + [parameter["name"] for parameter in callback["parameters"]]
        optional = [name for name, parameter in zip(names[1:], callback["parameters"]) if parameter["type"]["kind"] == "object"]
        arguments = []
        for parameter in callback["parameters"]:
            described, name = parameter["type"], parameter["name"]
            if described["kind"] == "object":
                root = self.root(described["class"])
                arguments.append("%s.taking(Runtime.owned(%s(%s)))" % (described["class"], root["lifetime"]["retain"], name))
            elif described["kind"] in C_NUMBERS or described["kind"] in ("enum", "struct"):
                arguments.append(self.from_c(described, name, where))
            else:
                stop("%s: a callback with a parameter of the kind '%s' has no form in Swift yet" % (where, described["kind"]))
        invoke = [
            "{ %s in" % ", ".join(names),
            "    guard %s else { return }" % ", ".join("let " + name for name in ["context"] + optional),
            "    let kept = Unmanaged<Kept<%s>>.fromOpaque(context).takeUnretainedValue()" % closure,
            "    MainActor.assumeIsolated {",
            "        kept.body(%s)" % ", ".join(arguments),
            "    }",
            "}",
        ]
        if callback["lifetime"] == "retained":
            out.append("/// The callback the library keeps for a closure: the closure is held until the library lets")
            out.append("/// the callback go.")
            out.append("@MainActor")
            out.append("private func %s(_ body: (%s)?) -> %s {" % (self.keeper(callback), closure, callback["cName"]))
            out.append("    guard let body else {")
            out.append("        return %s()" % callback["cName"])
            out.append("    }")
            out.append("    return %s(context: Runtime.keep(body), invoke: %s" % (callback["cName"], invoke[0]))
            out.extend("    " + line for line in invoke[1:-1])
            out.append("    }, release: Runtime.release)")
            out.append("}")
        else:
            out.append("/// The callback of a closure the library calls before the function it is passed to returns.")
            out.append("@MainActor")
            out.append("private func %s<Result>(_ body: %s, _ call: (%s) -> Result) -> Result {" % (self.lender(callback), closure, callback["cName"]))
            out.append("    withoutActuallyEscaping(body) { body in")
            out.append("        let kept = Kept(body)")
            out.append("        return withExtendedLifetime(kept) {")
            out.append("            call(%s(context: Unmanaged.passUnretained(kept).toOpaque(), invoke: %s" % (callback["cName"], invoke[0]))
            out.extend("            " + line for line in invoke[1:-1])
            out.append("            }))")
            out.append("        }")
            out.append("    }")
            out.append("}")
        out.append("")

    def operations(self, entry):
        """The methods of a class Swift writes as functions, with the kind of each."""
        for operation in entry["methods"]:
            yield operation, "static" if operation["static"] else "method"

    def emit_method(self, out, entry, operation, kind, taken):
        where = "%s.%s" % (entry["name"], operation["name"])
        signature, key = self.signature(operation, kind, where)
        name = escape(operation["name"])
        returns = operation["returns"]
        arrow = "" if returns["kind"] == "void" else " -> %s" % self.swift_type(returns, where)
        override = "override " if kind == "method" and ("func", operation["name"], key) in taken else ""
        static = "static " if kind == "static" else ""
        names = {parameter["name"]: escape(parameter["name"]) for parameter in operation["parameters"]}
        receiver = "handle" if kind == "method" else None
        out.extend(doc(operation["doc"], "    "))
        if returns["kind"] != "void" and kind == "method" and not operation["const"]:
            out.append("    @discardableResult")
        out.append("    public %s%sfunc %s%s%s {" % (override, static, name, signature, arrow))
        out.extend("        " + line for line in self.call(operation, receiver, names, where))
        out.append("    }")
        out.append("")
        return ("func", operation["name"], key)

    def emit_property(self, out, entry, found, taken):
        where = "%s.%s" % (entry["name"], found["name"])
        name = self.property_name(found)
        swift_type = self.swift_type(found["type"], where)
        override = "override " if ("var", name, "") in taken else ""
        out.extend(doc(found["doc"], "    "))
        getter = self.call(found["getter"], "handle", {}, where)
        if found["setter"]:
            parameter = found["setter"]["parameters"][0]["name"]
            out.append("    public %svar %s: %s {" % (override, escape(name), swift_type))
            out.append("        get {")
            out.extend("            " + line for line in getter)
            out.append("        }")
            out.append("        set {")
            out.extend("            " + line for line in self.call(found["setter"], "handle", {parameter: "newValue"}, where))
            out.append("        }")
            out.append("    }")
        else:
            out.append("    public %svar %s: %s {" % (override, escape(name), swift_type))
            out.extend("        " + line for line in getter)
            out.append("    }")
        out.append("")
        return ("var", name, "")

    def members_of_ancestors(self, entry, members):
        taken = set()
        for ancestor in self.ancestors(entry["name"]):
            taken |= members[ancestor["name"]]
        return taken

    def emit_value(self, out, entry):
        """A value of the library: a copy this object owns."""
        name = entry["name"]
        out.extend(doc(entry["doc"]))
        out.append("@MainActor")
        out.append("public final class %s {" % name)
        out.append("    internal let handle: OpaquePointer")
        out.append("")
        out.append("    internal init(owning handle: OpaquePointer) {")
        out.append("        _ = Runtime.verified")
        out.append("        self.handle = handle")
        out.append("    }")
        out.append("")
        out.append("    isolated deinit {")
        out.append("        %s(handle)" % entry["lifetime"]["release"])
        out.append("    }")
        out.append("")
        for operation in entry["constructors"]:
            where = "%s.init" % name
            signature, _ = self.signature(operation, "constructor", where)
            names = {parameter["name"]: escape(parameter["name"]) for parameter in operation["parameters"]}
            lines = self.call(dict(operation, returns={"kind": "value", "class": name}), None, names, where)
            out.extend(doc(operation["doc"], "    "))
            out.append("    public convenience init%s {" % signature)
            out.extend("        " + line for line in lines[:-1])
            out.append("        self.init(owning: %s)" % self.unwrapped(lines[-1], name))
            out.append("    }")
            out.append("")
        for constant in entry["constants"]:
            out.extend(doc(constant["doc"], "    "))
            out.append("    public static var %s: %s {" % (escape(constant["name"]), name))
            out.append("        %s(owning: Runtime.owned(%s()))" % (name, constant["cName"]))
            out.append("    }")
            out.append("")
        for found in entry["properties"]:
            self.emit_property(out, entry, found, set())
        for operation, kind in self.operations(entry):
            self.emit_method(out, entry, operation, kind, set())
        if out[-1] == "":
            out.pop()
        out.append("}")
        out.append("")

    @staticmethod
    def unwrapped(line, name):
        """`return Name(owning: X)` -> `X`: the reference a constructor hands to its class."""
        opening = "return %s(owning: " % name
        if not line.startswith(opening) or not line.endswith(")"):
            stop("%s: the call of a constructor is not what this generator expects (%s)" % (name, line))
        return line[len(opening) : -1]

    def emit_object(self, out, entry, members):
        """A class of the library: a Swift object is one reference to an object of it."""
        name, base = entry["name"], entry["base"]
        root = self.root(name)
        taken = self.members_of_ancestors(entry, members)
        own = set()
        out.extend(doc(entry["doc"]))
        out.append("@MainActor")
        out.append("public class %s%s {" % (name, ": " + base if base else ""))
        if not base:
            out.append("    /// The reference of the C ABI this object owns (PandaUI/bindings: CPandaUI/Host.hpp turns it into")
            out.append("    /// the view of the library). For the host of the interface.")
            out.append("    @_spi(Host) public let handle: OpaquePointer")
            out.append("")
            out.append("    /// Takes a reference the caller owns: the object releases it.")
            out.append("    @_spi(Host) public init(owning handle: OpaquePointer) {")
            out.append("        _ = Runtime.verified")
            out.append("        self.handle = handle")
            out.append("    }")
            out.append("")
            out.append("    isolated deinit {")
            out.append("        %s(handle)" % root["lifetime"]["release"])
            out.append("    }")
            out.append("")
            out.append("    /// One more reference to the object, for the host to own: released there, once, by")
            out.append("    /// %s." % root["lifetime"]["release"])
            out.append("    @_spi(Host) public func retainedHandle() -> OpaquePointer {")
            out.append("        Runtime.owned(%s(handle))" % root["lifetime"]["retain"])
            out.append("    }")
            out.append("")
        else:
            out.append("    @_spi(Host) public override init(owning handle: OpaquePointer) {")
            out.append("        super.init(owning: handle)")
            out.append("    }")
            out.append("")
        for operation in entry["constructors"]:
            where = "%s.init" % name
            signature, key = self.signature(operation, "constructor", where)
            names = {parameter["name"]: escape(parameter["name"]) for parameter in operation["parameters"]}
            lines = self.call(dict(operation, returns={"kind": "value", "class": name}), None, names, where)
            override = "override " if ("init", "", key) in taken else ""
            own.add(("init", "", key))
            out.extend(doc(operation["doc"], "    "))
            out.append("    public %sinit%s {" % (override, signature))
            if base:
                out.extend("        " + line for line in lines[:-1])
                out.append("        super.init(owning: %s)" % self.unwrapped(lines[-1], name))
            else:
                out.append("        _ = Runtime.verified")
                out.extend("        " + line for line in lines[:-1])
                out.append("        handle = %s" % self.unwrapped(lines[-1], name))
            out.append("    }")
            out.append("")
        for found in entry["properties"]:
            own.add(self.emit_property(out, entry, found, taken))
        for operation, kind in self.operations(entry):
            own.add(self.emit_method(out, entry, operation, kind, taken))
        # What a base class does and this class does not: said to the compiler, so the call is not
        # written, and refused by the library when it is made through the base class.
        for ancestor in self.ancestors(name):
            for operation, kind in self.operations(ancestor):
                if name in operation.get("unavailableIn", []) and kind == "method":
                    where = "%s.%s" % (ancestor["name"], operation["name"])
                    signature, _ = self.signature(operation, kind, where)
                    returns = operation["returns"]
                    arrow = "" if returns["kind"] == "void" else " -> %s" % self.swift_type(returns, where)
                    out.append("    @available(*, unavailable, message: \"A %s does not have %s of %s.\")" % (name, operation["name"], ancestor["name"]))
                    out.append("    public override func %s%s%s {" % (escape(operation["name"]), signature, arrow))
                    out.append("        fatalError(\"A %s does not have %s of %s.\")" % (name, operation["name"], ancestor["name"]))
                    out.append("    }")
                    out.append("")
        if not base:
            out.append("    /// Whether the two objects stand for the same object of the library: a Swift object is a")
            out.append("    /// reference, and the library may be asked for the same view twice.")
            out.append("    public func isSame(as other: %s) -> Bool {" % name)
            out.append("        let result = %s(handle) == %s(other.handle)" % (root["lifetime"]["identity"], root["lifetime"]["identity"]))
            out.append("        Runtime.check()")
            out.append("        return result")
            out.append("    }")
            out.append("")
        if out[-1] == "":
            out.pop()
        out.append("}")
        out.append("")
        members[name] = own

    def emit_factory(self, out, root):
        name = root["name"]
        derived = [entry for entry in self.d["classes"] if entry["kind"] == "object" and entry is not root and self.root(entry["name"]) is root]
        out.append("extension %s {" % name)
        out.append("    /// The Swift object for a reference the caller owns, of the class the object of the library is")
        out.append("    /// of — the nearest one this module has. The object releases the reference.")
        out.append("    @_spi(Host) public static func taking(_ handle: OpaquePointer) -> Self {")
        out.append("        guard let className = %s(handle) else {" % root["lifetime"]["className"])
        out.append("            Runtime.check()")
        out.append("            fatalError(\"PandaUI: a reference to no object\")")
        out.append("        }")
        out.append("        let made: %s" % name)
        out.append("        switch String(cString: className) {")
        for entry in derived:
            out.append("        case \"%s\": made = %s(owning: handle)" % (entry["name"], entry["name"]))
        out.append("        default: made = %s(owning: handle)" % name)
        out.append("        }")
        out.append("        guard let object = made as? Self else {")
        out.append("            fatalError(\"PandaUI: the library gave a \\(type(of: made)) where a \\(Self.self) is expected\")")
        out.append("        }")
        out.append("        return object")
        out.append("    }")
        out.append("}")
        out.append("")

    def emit_function(self, out, operation):
        where = operation["name"]
        signature, _ = self.signature(operation, "function", where)
        returns = operation["returns"]
        arrow = "" if returns["kind"] == "void" else " -> %s" % self.swift_type(returns, where)
        names = {parameter["name"]: escape(parameter["name"]) for parameter in operation["parameters"]}
        out.extend(doc(operation["doc"]))
        out.append("@MainActor")
        out.append("public func %s%s%s {" % (escape(operation["name"]), signature, arrow))
        out.extend("    " + line for line in self.call(operation, None, names, where))
        out.append("}")
        out.append("")

    def source(self):
        d = self.d
        out = []
        out.append("// The Swift module of %s: every type and call of the library, each made through the C ABI" % d["library"])
        out.append("// (%s). Written by bindings/swift/generate.py from the description of the API; not edited by" % self.abi["module"])
        out.append("// hand. The runtime it stands on and the conveniences are the sources next to it.")
        out.append("")
        out.append("internal import %s" % self.abi["module"])
        out.append("")
        out.append("/// The description of the API these sources were written from: a library made from another")
        out.append("/// answers with another signature.")
        out.append("internal enum Generated {")
        out.append("    static let abiVersion: UInt32 = %d" % self.abi["version"])
        out.append("    static let apiSignature = \"%s\"" % self.abi["signature"])
        out.append("}")
        out.append("")
        if d["enums"]:
            out.append("// MARK: - Enums")
            out.append("")
        for enum in d["enums"]:
            self.emit_enum(out, enum)
        if d["structs"]:
            out.append("// MARK: - Structures")
            out.append("")
        for struct in d["structs"]:
            self.emit_struct(out, struct)
        if d["callbacks"]:
            out.append("// MARK: - Callbacks")
            out.append("")
        for callback in d["callbacks"]:
            self.emit_callback(out, callback)
        members = {}
        for entry in d["classes"]:
            out.append("// MARK: - %s" % entry["name"])
            out.append("")
            if entry["kind"] == "value":
                self.emit_value(out, entry)
            else:
                self.emit_object(out, entry, members)
                if not entry["base"]:
                    self.emit_factory(out, entry)
        if d["functions"]:
            out.append("// MARK: - Functions")
            out.append("")
        for operation in d["functions"]:
            self.emit_function(out, operation)
        while out and out[-1] == "":
            out.pop()
        return "\n".join(out) + "\n"


def main():
    parser = argparse.ArgumentParser(description="Writes the Swift module of a library from the description of its API.")
    parser.add_argument("--description", required=True, help="the description of the API (.api.json)")
    parser.add_argument("--output", required=True, help="the Swift source to write")
    arguments = parser.parse_args()

    with open(arguments.description, encoding="utf-8") as file:
        generator = Generator(json.load(file))
    text = generator.source()
    os.makedirs(os.path.dirname(os.path.abspath(arguments.output)), exist_ok=True)
    with open(arguments.output, "w", encoding="utf-8", newline="\n") as file:
        file.write(text)


if __name__ == "__main__":
    main()
