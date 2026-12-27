#!/usr/bin/env python3
"""Writes the Swift module of a library from the description of its API.

    generate.py --description PandaUI.api.json --output <dir>/PandaUI.swift [--runtime <dir>/Runtime.swift]

The output is one Swift 6 source: a class per class of objects, a structure per plain structure,
per value, per handle, per part of an object and per object the library lends, an enum per enum
and per namespace of functions, a function per function — each a call of the C ABI (the module
CPandaUI). The runtime the generated code stands on is written next to it from Runtime.swift.in,
under the names of the library, so the modules of two libraries are compiled into one program.
Both are compiled with the sources of the library written by hand (Sources/): the conveniences
only Swift has.

Reads the description only (bindings/api/extract.py writes it): no header of the library, no
Clang. What is Swift's own is decided here (README.md of this folder): the names, the labels of
the arguments, the default values, which callback is a trailing closure, what is a structure of
Swift and what a reference. Only the Python standard library is needed.
"""

import argparse
import json
import os
import re
import sys

SUPPORTED_FORMAT = 5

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
    "usize": "Int",
    "float32": "Float",
    "float64": "Double",
}

# The numbers Swift code is given as the C ABI has them. Every other whole number is an Int: a
# count, an index, a number of lines. A 64-bit number without a sign is the name of something (the
# id of a tab, of an asset) and keeps all of its bits.
AS_IS = ("bool", "float32", "float64", "uint64", "usize")

KEYWORDS = {
    "associatedtype", "class", "deinit", "enum", "extension", "fileprivate", "func", "import", "init", "inout",
    "internal", "let", "open", "operator", "private", "precedencegroup", "protocol", "public", "rethrows", "static",
    "struct", "subscript", "typealias", "var", "break", "case", "catch", "continue", "default", "defer", "do", "else",
    "fallthrough", "for", "guard", "if", "in", "repeat", "return", "throw", "switch", "where", "while", "Any", "as",
    "await", "false", "is", "nil", "self", "Self", "super", "throws", "true", "try",
}


# The members this generator gives the types it writes: one of the library by such a name is
# written with the name of its class (`windowHandle`).
OWN_MEMBERS = {"handle", "owner", "bridged", "unique", "retainedHandle", "taking", "lent", "attach", "isPeer", "objectIdentity"}


def stop(message):
    sys.exit("bindings/swift/generate.py: " + message)


def escape(name):
    return "`%s`" % name if name in KEYWORDS else name


def lower_camel(name):
    """IBeam -> iBeam, ResizeEW -> resizeEW, URLField -> urlField, LEFT_SHIFT -> leftShift,
    KEY_0 -> key0, ASSET_KIND -> assetKind: a case of an enum, a constant in Swift."""
    if "_" in name and name == name.upper():
        words = [word.lower() for word in name.split("_") if word]
        return words[0] + "".join(word[:1].upper() + word[1:] for word in words[1:]) if words else name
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


class Passed:
    """How one argument reaches a function of the C ABI: the statements before the call, the
    closures the call is made inside, what is written in the call, the statements after it."""

    def __init__(self):
        self.before, self.layers, self.arguments, self.after = [], [], [], []


class Crossing:
    """How a function the library calls — a callback, a method of a table — reaches the code of
    Swift: the names its arguments have in the closure of the C ABI, the ones that have to be
    there, the statements before the call, the arguments of the call, the statements after it,
    what is answered when there is nothing to call, the result as the C ABI has it (None — the
    function returns nothing) and whether that result is only carried across."""

    def __init__(self):
        self.names, self.there, self.setup, self.arguments, self.finish = [], [], [], [], []
        self.fallback, self.made, self.unchecked = "", None, False


class Generator:
    def __init__(self, described):
        if described.get("format") != SUPPORTED_FORMAT:
            stop("the description has the format %r, this generator reads the format %d" % (described.get("format"), SUPPORTED_FORMAT))
        self.d = described
        self.abi = described["abi"]
        self.enums = {enum["name"]: enum for enum in described["enums"]}
        self.structs = {struct["name"]: struct for struct in described["structs"]}
        self.handles = {handle["name"]: handle for handle in described["handles"]}
        self.lists = {listed["name"]: listed for listed in described["lists"]}
        self.classes = {entry["name"]: entry for entry in described["classes"]}
        self.callbacks = {callback["cName"]: callback for callback in described["callbacks"]}
        # The classes the code of a caller derives from, by the name of the class. A table of
        # methods without a class (the script of a game) is of the sources written by hand.
        self.made = {protocol["class"]: protocol for protocol in described["protocols"] if "class" in protocol}
        for name, protocol in self.made.items():
            if self.classes[name]["base"] or "peer" not in protocol:
                stop("%s: a class a caller derives from is the first of its hierarchy, and its objects may be owned by "
                     "an object of the caller, or it has no form in Swift yet" % name)
        self.library = described["library"]
        self.string = described["runtime"]["string"]["cName"]
        # The names the rules give in Swift (the rules, "names"): the member — `View::insertSubview`
        # — and how a program of Swift writes it: `insertSubview(_:at:)`.
        self.renamed = described.get("names", {}).get("swift", {})
        # The bytes of a list are data, not counts: a byte stays a byte ([UInt8]), where every
        # other whole number is an Int. The numbers of an array are as the structure of C holds
        # them.
        def mark(node):
            if isinstance(node, dict):
                if node.get("kind") == "array" or (node.get("kind") == "list" and node["of"]["kind"] in ("uint8", "int8")):
                    node["of"]["exact"] = True
                for value in node.values():
                    mark(value)
            elif isinstance(node, list):
                for value in node:
                    mark(value)
        mark(described)
        # A type declared in a namespace of functions is written in it: Physics3DAPI.RaycastHit.
        namespaces = {namespace["name"] for namespace in described["namespaces"]}
        self.names = {}
        for entry in described["enums"] + described["structs"] + described["classes"]:
            nested = entry.get("scope") in namespaces
            self.names[entry["name"]] = "%s.%s" % (entry["scope"], entry["local"]) if nested else entry["name"]
        # A type of another library is the one of the Swift module of that library, named with
        # the module: this one may have a type of the same name.
        self.imports = described.get("imports", [])
        self.imported_structs = []
        for imported in self.imports:
            for entry in imported["enums"] + imported["structs"]:
                nested = entry.get("scope") in imported["namespaces"]
                written = "%s.%s" % (entry["scope"], entry["local"]) if nested else entry["local"]
                self.names[entry["name"]] = "%s.%s" % (imported["library"], written)
            self.enums.update({enum["name"]: enum for enum in imported["enums"]})
            self.structs.update({struct["name"]: struct for struct in imported["structs"]})
            self.imported_structs.extend(imported["structs"])
        numbers = {handle["underlying"] for handle in described["handles"]}
        if len(numbers) > 1:
            stop("the handles of a library are of one number type here, and these are of %s" % ", ".join(sorted(numbers)))
        self.handle_number = C_NUMBERS[numbers.pop()] if numbers else None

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

    def derived_from(self, name):
        """The class a caller derives from that a class is, or is derived from: its protocol, or
        None for a class of a hierarchy the library alone makes the objects of."""
        return self.made.get(self.root(name)["name"]) if self.classes[name]["kind"] == "object" else None

    def methods_of(self, name):
        """The methods of the table of its hierarchy that a class declares: the ones the library
        calls, and a class of Swift derived from it overrides."""
        protocol = self.derived_from(name) if name in self.classes else None
        return [method for method in protocol["methods"] if method["class"] == name] if protocol else []

    def accessed(self, method):
        """The property a method of a table reads or writes, and which it does ("getter",
        "setter"): `setHighlighted` is the setter of `isHighlighted`. None for a method that is one."""
        for found in self.classes[method["class"]]["properties"]:
            for accessor in ("getter", "setter"):
                if found[accessor] and self.overridable(self.classes[method["class"]], found[accessor]) is method:
                    return found, accessor
        return None

    def is_record(self, name):
        """A value whose fields are all of it: a structure of Swift, converted at the border."""
        entry = self.classes[name]
        return entry["kind"] == "value" and bool(entry.get("record"))

    def reference_of(self, described, expression):
        """The reference of the C ABI behind a Swift value that has one: an object, a value kept
        behind a reference, an object the library lends, a part (the reference of its object)."""
        entry = self.classes[described["class"]]
        while entry["kind"] == "part":
            expression += ".owner"
            entry = self.classes[entry["owner"]]
        return expression + ".handle"

    @staticmethod
    def operations_of(entry):
        """Every operation of a class or of a structure, the accessors of its properties too."""
        for operation in entry.get("constructors", []):
            yield operation
        for found in entry.get("properties", []):
            yield found["getter"]
            if found["setter"]:
                yield found["setter"]
        for operation in entry.get("methods", []):
            yield operation

    # ---------------------------------------------------------------- types

    def swift_type(self, described, where):
        kind = described["kind"]
        optional = "?" if described.get("nullable") else ""
        if described.get("optional"):
            return self.swift_type(self.present(described), where) + "?"
        if kind == "void":
            return "Void"
        if kind in AS_IS or described.get("exact"):
            return C_NUMBERS[kind]
        if kind in C_NUMBERS:
            return "Int"
        if kind == "array":
            return "[%s]" % self.swift_type(described["of"], where)
        if kind == "string":
            return "String"
        if kind == "token":
            return "UnsafeMutableRawPointer?"
        if kind in ("enum", "struct"):
            return self.names[described["name"]]
        if kind == "handle":
            return described["name"]
        if kind == "list":
            return "[%s]" % self.swift_type(described["of"], where)
        if kind in ("object", "value", "borrowed", "part"):
            return self.names[described["class"]] + optional
        if kind == "callback":
            callback = self.callbacks[described["name"]]
            closure = self.closure_type(callback, where)
            return closure if callback["lifetime"] == "scoped" else "(%s)?" % closure
        stop("%s: a value of the kind '%s' has no form in Swift here" % (where, kind))

    def closure_type(self, callback, where):
        parameters = []
        for parameter in callback["parameters"]:
            written = self.swift_type(parameter["type"], where)
            parameters.append("inout " + written if parameter.get("access") == "inout" else written)
        # A closure the library calls on a worker thread crosses to it: it is of no actor.
        actor = "@Sendable" if callback.get("thread") == "worker" else "@MainActor"
        return "%s (%s) -> %s" % (actor, ", ".join(parameters), self.swift_type(callback["returns"], where))

    @staticmethod
    def present(described):
        """The type of a value that may be absent, when it is there."""
        return {key: value for key, value in described.items() if key != "optional"}

    def c_type(self, described, where):
        """The type a plain value has in the C ABI, as Swift names it."""
        kind = described["kind"]
        if kind in C_NUMBERS:
            return C_NUMBERS[kind]
        if kind == "enum":
            return C_NUMBERS[self.enums[described["name"]]["underlying"]]
        if kind == "struct":
            return self.structs[described["name"]]["cName"]
        if kind == "handle":
            return self.handle_number
        stop("%s: a value of the kind '%s' that may be absent has no form in Swift here" % (where, kind))

    def c_zero(self, described, where):
        """A value of the C ABI for a call to write its answer into."""
        kind = described["kind"]
        if kind == "bool":
            return "false"
        if kind == "struct":
            return "%s()" % self.c_type(described, where)
        return "%s(0)" % self.c_type(described, where)

    def to_c(self, described, name, where):
        """The expression that passes a Swift value that is plain in C — a number, an enum, a
        handle, a token, a structure — or one behind a reference."""
        kind = described["kind"]
        if kind in AS_IS or kind == "token" or described.get("exact"):
            return name
        if kind == "array":
            # In C the numbers lie in the structure: as many as it has, the missing ones zero.
            return "Runtime.tuple(of: %s)" % name
        if kind in C_NUMBERS:
            return "%s(clamping: %s)" % (C_NUMBERS[kind], name)
        if kind == "enum":
            return "%s.rawValue" % name
        if kind in ("struct", "handle"):
            return "%s.bridged" % name
        if kind in ("object", "borrowed", "part") or (kind == "value" and not self.is_record(described["class"])):
            return self.reference_of(described, name + "?" if described.get("nullable") else name)
        stop("%s: a parameter of the kind '%s' has no form in Swift here" % (where, kind))

    def from_c(self, described, expression, where):
        """The expression that makes a Swift value of what the C ABI gave by value (a field, an
        argument, an item)."""
        kind = described["kind"]
        if kind in AS_IS or kind == "token" or described.get("exact"):
            return expression
        if kind == "array":
            return "Runtime.items(of: %s)" % expression
        if kind in C_NUMBERS:
            return "Int(clamping: %s)" % expression
        if kind == "enum":
            enum = self.enums[described["name"]]
            if enum["flags"] or enum["open"]:
                return "%s(rawValue: %s)" % (self.names[enum["name"]], expression)
            return "Runtime.enumeration(%s) as %s" % (expression, self.names[enum["name"]])
        if kind == "struct":
            return "%s(bridging: %s)" % (self.names[described["name"]], expression)
        if kind == "handle":
            return "%s(bridging: %s)" % (described["name"], expression)
        stop("%s: a value of the kind '%s' has no form in Swift here" % (where, kind))

    def taken(self, described, reference, where):
        """The expression that makes the Swift value of a reference of the C ABI the caller owns
        (`reference` is there: checked)."""
        kind, name = described["kind"], self.names[described["class"]]
        if kind == "object":
            return "%s.taking(%s)" % (name, reference)
        if kind == "value":
            return "%s(%s: %s)" % (name, "taking" if self.is_record(described["class"]) else "owning", reference)
        if kind == "borrowed":
            return "%s(lent: %s)" % (name, reference)
        stop("%s: a value of the kind '%s' is not held by a reference" % (where, kind))

    def lent(self, described, reference, where):
        """The same for a reference the library lends for the time of a call (a callback is
        given it): the Swift value holds one of its own."""
        kind, entry = described["kind"], self.classes[described["class"]]
        if kind == "object" and self.derived_from(entry["name"]):
            return "%s.lent(%s)" % (self.names[entry["name"]], reference)
        if kind == "object":
            return "%s.taking(Runtime.owned(%s(%s)))" % (self.names[entry["name"]], self.root(entry["name"])["lifetime"]["retain"], reference)
        if kind == "value" and self.is_record(entry["name"]):
            return "%s(reading: %s)" % (self.names[entry["name"]], reference)
        if kind == "value" and entry.get("unique"):
            stop("%s: a callback given a value of one owner (%s) has no form in Swift" % (where, entry["name"]))
        if kind == "value":
            return "%s(owning: Runtime.owned(%s(%s)))" % (self.names[entry["name"]], entry["lifetime"]["copy"], reference)
        if kind == "borrowed":
            return "%s(lent: %s)" % (self.names[entry["name"]], reference)
        stop("%s: a value of the kind '%s' is not held by a reference" % (where, kind))

    def default(self, parameter, where):
        """The default value of a parameter, as Swift writes it; None — the argument is required."""
        default, described = parameter.get("default"), parameter["type"]
        kind = described["kind"]
        if not default or default["kind"] == "expression" or parameter.get("access") == "inout":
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
            if kind == "list":
                return "[]"
            if kind == "token" or described.get("nullable") or described.get("optional"):
                return "nil"
            if kind == "struct":
                return "%s()" % self.names[described["name"]]
            if kind == "handle":
                return "%s()" % described["name"]
            if kind == "value":
                return "%s()" % self.names[described["class"]]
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

    def named(self, owner, operation):
        """What the rules call an operation in Swift, as its name, the labels of its arguments
        and whether it is a property: `insertSubview(_:at:)` is ("insertSubview", [None, "at"],
        False), and a name written without the parentheses — `zero` — is a property that is
        read, ("zero", [], True). None — the rules say nothing, and the name is the one of the
        library with the labels of labels(). `owner`: the class, the structure or the namespace
        the operation is of — a class answers for the ones it derives from too —, "" for a
        function of the library itself, None for what has no name in C++ (a callback)."""
        cpp = operation.get("cpp") or {}
        if owner is None or not cpp.get("name") or not self.renamed:
            return None
        owners = [owner]
        while owners[-1] in self.classes and self.classes[owners[-1]].get("base"):
            owners.append(self.classes[owners[-1]]["base"])
        for each in owners:
            stem = "%s::%s" % (each, cpp["name"]) if each else cpp["name"]
            written = self.renamed.get(stem + cpp.get("signature", "")) or self.renamed.get(stem)
            if written is None:
                continue
            if re.fullmatch(r"\w+", written):
                if operation["parameters"] or operation["returns"]["kind"] == "void":
                    stop("the rules: '%s' is named a property in Swift ('%s'), and a property takes nothing "
                         "and gives a value" % (stem, written))
                return written, [], True
            match = re.fullmatch(r"(\w+)\(((?:\w+:)*)\)", written)
            if not match:
                stop("the rules: the name of '%s' in Swift is written '%s', not as name(label:label:) or as "
                     "the name of a property" % (stem, written))
            labels = [None if label == "_" else label for label in match.group(2).split(":")[:-1]]
            if len(labels) != len(operation["parameters"]):
                stop("the rules: '%s' has %d label(s) and %s takes %d argument(s)" % (
                    written, len(labels), stem, len(operation["parameters"])))
            return match.group(1), labels, False
        return None

    def labels(self, operation, kind, owner=None):
        """The argument label of every parameter: None — the argument is written without one.
        The rules may say them (named()); what follows is the rule for the rest.

        A constructor and a static function name every argument, but the one the function is
        named after (`.scale(0.8)`). In a method and a function the first argument is the object
        of the call when it is a view, or the only thing the call is given besides its closures
        (`addSubview(view)`, `animate(animation) { … }`); a flag says what it is unless the
        function sets it (`setHidden(true)`)."""
        parameters = operation["parameters"]
        names = [parameter["name"] for parameter in parameters]
        if not parameters:
            return []
        named = self.named(owner, operation)
        if named:
            return named[1]
        if kind in ("constructor", "static"):
            return [None if kind == "static" and index == 0 and name == operation["name"] else name for index, name in enumerate(names)]
        if kind == "namespace":
            # A function of a namespace is called as the library calls it: what it works on
            # first, and the rest by name (`TransformComponentAPI.setPosition(entity, pos: …)`).
            return [None] + names[1:]
        first = parameters[0]["type"]
        others_are_closures = all(p["type"]["kind"] == "callback" for p in parameters[1:])
        unlabeled = first["kind"] == "object"
        if not unlabeled and others_are_closures:
            unlabeled = first["kind"] != "bool" or operation["name"].startswith("set")
        return [None if unlabeled else names[0]] + names[1:]

    def signature(self, operation, kind, where, owner=None):
        """`(_ view: View, index: Int)` and the key two declarations that Swift takes for one share."""
        parts, key = [], []
        for parameter, label in zip(operation["parameters"], self.labels(operation, kind, owner)):
            name = escape(parameter["name"])
            swift_type = self.swift_type(parameter["type"], where)
            if parameter.get("access") == "inout":
                swift_type = "inout " + swift_type
            # A label written before the name of its argument may be a word of the language
            # (`for event: ControlEvent`); the three a declaration reads as its own may not.
            said = escape(label) if label in ("inout", "var", "let") else label
            written = "%s: %s" % (name, swift_type) if label == parameter["name"] else "%s %s: %s" % (said or "_", name, swift_type)
            default = self.default(parameter, where)
            parts.append(written + (" = " + default if default else ""))
            key.append("%s:%s" % (label or "_", swift_type))
        return "(%s)" % ", ".join(parts), ",".join(key)

    # ---------------------------------------------------------------- a call

    def passed(self, described, name, where, access="in"):
        """How the Swift value `name` of a parameter is passed to a function of the C ABI."""
        kind, result = described["kind"], Passed()
        plain = name.strip("`").replace(".", "_")
        record = kind == "value" and self.is_record(described["class"])
        if described.get("optional"):
            # In the C ABI the address of the value, or no address: there for the time of the call.
            if access == "inout":
                stop("%s: a place of a value that may be absent has no form in Swift here" % where)
            present = self.present(described)
            made = self.to_c(present, "$0", where)
            result.before = ["let %sBridged: %s? = %s" % (plain, self.c_type(present, where), name if made == "$0" else "%s.map { %s }" % (name, made))]
            result.layers = ["Runtime.withValue(%sBridged) { %sAddress in %%s }" % (plain, plain)]
            result.arguments = ["%sAddress" % plain]
            return result
        if access == "inout":
            if record:
                # The value of the caller in the form of C for the time of the call, read back
                # after it.
                release = self.classes[described["class"]]["lifetime"]["release"]
                result.before = ["let %sBridged = %s.bridged()" % (plain, name), "defer { %s(%sBridged) }" % (release, plain)]
                result.arguments = ["%sBridged" % plain]
                result.after = ["%s = %s(reading: %sBridged)" % (name, self.names[described["class"]], plain)]
            elif kind == "value":
                result.arguments = ["%s.unique()" % name]  # changed where it is
            else:
                result.before = ["var %sBridged = %s" % (plain, self.to_c(described, name, where))]
                result.arguments = ["&%sBridged" % plain]
                result.after = ["%s = %s" % (name, self.from_c(described, "%sBridged" % plain, where))]
        elif kind == "string":
            result.layers = ["Runtime.withText(%s) { %sBytes, %sCount in %%s }" % (name, plain, plain)]
            result.arguments = ["%sBytes" % plain, "%sCount" % plain]
        elif kind == "callback":
            callback = self.callbacks[described["name"]]
            if callback["lifetime"] == "retained":
                result.before = ["let %sBridged = %s(%s)" % (plain, self.keeper(callback), name)]
            else:
                result.layers = ["%s(%s) { %sBridged in %%s }" % (self.lender(callback), name, plain)]
            result.arguments = ["%sBridged" % plain]
        elif record:
            release = self.classes[described["class"]]["lifetime"]["release"]
            if described.get("nullable"):
                result.before = ["let %sBridged = %s?.bridged()" % (plain, name),
                                 "defer { if let %sBridged { %s(%sBridged) } }" % (plain, release, plain)]
            else:
                result.before = ["let %sBridged = %s.bridged()" % (plain, name), "defer { %s(%sBridged) }" % (release, plain)]
            result.arguments = ["%sBridged" % plain]
        elif kind == "list":
            item = described["of"]
            if item["kind"] == "string":
                result.layers = ["Runtime.withTexts(%s) { %sItems, %sCount in %%s }" % (name, plain, plain)]
                result.arguments = ["%sItems" % plain, "%sCount" % plain]
                return result
            if item["kind"] == "value" and self.is_record(item["class"]):
                release = self.classes[item["class"]]["lifetime"]["release"]
                result.before = ["let %sItems: [OpaquePointer?] = %s.map { $0.bridged() }" % (plain, name),
                                 "defer { %sItems.forEach { %s($0) } }" % (plain, release)]
            elif item["kind"] in ("object", "value"):
                result.before = ["let %sItems: [OpaquePointer?] = %s.map { %s }" % (plain, name, self.to_c(item, "$0", where))]
            elif item["kind"] in AS_IS or item["kind"] == "token" or item.get("exact"):
                result.before = ["let %sItems = %s" % (plain, name)]
            else:
                result.before = ["let %sItems = %s.map { %s }" % (plain, name, self.to_c(item, "$0", where))]
            result.layers = ["%sItems.withUnsafeBufferPointer { %sBuffer in %%s }" % (plain, plain)]
            result.arguments = ["%sBuffer.baseAddress" % plain, "%sBuffer.count" % plain]
        else:
            result.arguments = [self.to_c(described, name, where)]
        return result

    def returned(self, described, where):
        """What a call returned as Swift has it: (False, the expression of the call `%s` — it
        checks the call itself) or (True, the expression of `result`, read after the check)."""
        kind = described["kind"]
        if kind == "reference":
            return False, "Runtime.owned(%s)"  # a constructor: the reference the new object is
        if kind == "peer":
            # A constructor of a class a caller derives from: the object of the library is made
            # for the object of Swift to own.
            return False, "Runtime.peer(%s) { %%s }" % described["begin"]
        if kind == "string":
            return False, "Runtime.text(taking: %s)"
        if kind in ("object", "value", "borrowed"):
            if described.get("nullable"):
                return True, "result.map { %s }" % self.taken(described, "$0", where)
            return False, self.taken(described, "Runtime.owned(%s)", where)
        if kind == "list":
            item = described["of"]
            if item["kind"] == "string":
                return True, "Runtime.texts(taking: result.items, result.count)"
            if item["kind"] in ("object", "value"):
                return True, "Runtime.list(taking: result.items, result.count) { %s }" % self.taken(item, "Runtime.owned($0)", where)
            return True, "Runtime.list(taking: result.items, result.count) { %s }" % self.from_c(item, "$0", where)
        return True, self.from_c(described, "result", where)

    def call(self, operation, receiver, names, where):
        """The lines of the body of a function that makes one call of the C ABI and returns its
        result. `receiver` is how the object of the call is passed (a Passed, or None), `names`
        the Swift name each parameter of the operation has."""
        lines, arguments, layers, written = [], [], [], []
        for passed in ([receiver] if receiver else []) + [
                self.passed(parameter["type"], names[parameter["name"]], where, parameter.get("access", "in"))
                for parameter in operation["parameters"]]:
            lines.extend(passed.before)
            layers.extend(passed.layers)
            arguments.extend(passed.arguments)
            written.extend(passed.after)
        expression = "%s(%s)" % (operation["cName"], ", ".join(arguments))
        for layer in reversed(layers):
            expression = layer % expression
        returns = operation["returns"]
        if returns["kind"] == "void":
            return lines + [expression, "Runtime.check()"] + written
        if returns.get("optional"):
            # The call says whether there is a value, and writes it into the place it is given.
            present = self.present(returns)
            arguments.append("&resultBridged")
            expression = "%s(%s)" % (operation["cName"], ", ".join(arguments))
            for layer in reversed(layers):
                expression = layer % expression
            return lines + ["var resultBridged = %s" % self.c_zero(present, where), "let result = %s" % expression, "Runtime.check()"] + written + [
                "return result ? %s : nil" % self.from_c(present, "resultBridged", where)]
        checked, made = self.returned(returns, where)
        if not checked and not written:
            return lines + ["return " + made % expression]
        if not checked:
            # What the call wrote goes back to the caller once the call is known to have been made.
            return lines + ["let result = " + made % expression] + written + ["return result"]
        return lines + ["let result = %s" % expression, "Runtime.check()"] + written + ["return %s" % made]

    @staticmethod
    def keeper(callback):
        return "kept" + callback["cName"]

    @staticmethod
    def lender(callback):
        return "with" + callback["cName"]

    def receiver(self, entry, operation):
        """How an operation of a class or of a structure is given what it is called on."""
        passed = Passed()
        if operation.get("static") or operation in entry.get("constructors", []):
            return None
        kind, name = entry["kind"], self.names[entry["name"]]
        if kind == "struct":
            if operation["const"]:
                passed.arguments = ["self.bridged"]
            else:
                passed.before = ["var selfBridged = self.bridged"]
                passed.arguments = ["&selfBridged"]
                passed.after = ["self = %s(bridging: selfBridged)" % name]
        elif kind == "value" and entry.get("record"):
            passed.before = ["let selfBridged = self.bridged()", "defer { %s(selfBridged) }" % entry["lifetime"]["release"]]
            passed.arguments = ["selfBridged"]
            if not operation["const"]:
                passed.after = ["self = %s(reading: selfBridged)" % name]
        elif kind == "value":
            passed.arguments = ["self.handle" if operation["const"] else "self.unique()"]
        else:
            passed.arguments = [self.reference_of({"class": entry["name"]}, "self")]
        return passed

    def changes(self, entry, operation):
        """Whether an operation changes the Swift value it is called on: a structure or a value
        the operation is not const for."""
        return entry["kind"] in ("struct", "value") and not entry.get("unique") and not operation.get("static") and not operation["const"]

    # ---------------------------------------------------------------- the parts of the file

    def nested(self, out, entry, lines):
        """Puts the declaration of a type where it is written: in the namespace it is declared
        in, or at the top."""
        if self.names[entry["name"]] != entry["name"]:
            out.append("extension %s {" % entry["scope"])
            out.extend("    " + line if line else "" for line in lines)
            out.append("}")
        else:
            out.extend(lines)
        out.append("")

    def declared(self, entry):
        """The name a type is declared by: its own in the namespace it is nested in."""
        return entry["local"] if self.names[entry["name"]] != entry["name"] else entry["name"]

    def emit_constants(self, out, entry, isolated, indent="    "):
        """The constants of a class, of a structure, of a namespace or of the library, each read
        from the library. One that is a number, a text or a structure is read on any thread; one
        that is a value of the library is of the main actor, as the value is. `isolated`: the
        type it is declared in is of the main actor."""
        for constant in entry["constants"]:
            where = "%s.%s" % (entry.get("name") or self.library, constant["name"])
            described = constant["type"]
            words = "static " if indent else ""
            if described["kind"] == "value":
                words = ("" if isolated else "@MainActor ") + "public " + words
            else:
                words = "public " + ("nonisolated " if isolated else "") + words
            out.extend(doc(constant["doc"], indent))
            out.append("%s%svar %s: %s {" % (indent, words, escape(lower_camel(constant["name"])), self.swift_type(described, where)))
            out.append("%s    _ = Runtime.verified" % indent)
            operation = {"cName": constant["cName"], "parameters": [], "returns": described}
            out.extend(indent + "    " + line for line in self.call(operation, None, {}, where))
            out.append("%s}" % indent)
            out.append("")

    def emit_enum(self, target, enum):
        raw = C_NUMBERS[enum["underlying"]]
        out = []
        out.extend(doc(enum["doc"]))
        if enum["flags"] or enum["open"]:
            protocols = "OptionSet, Hashable, Sendable" if enum["flags"] else "RawRepresentable, Hashable, Sendable"
            out.append("public struct %s: %s {" % (self.declared(enum), protocols))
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
                    out.append("    public static let %s: %s = []" % (name, self.names[enum["name"]]))
                else:
                    out.append("    public static let %s = %s(rawValue: %d)" % (name, self.names[enum["name"]], case["value"]))
        else:
            out.append("public enum %s: %s, Hashable, Sendable {" % (self.declared(enum), raw))
            for case in enum["cases"]:
                out.extend(doc(case["doc"], "    "))
                out.append("    case %s = %d" % (escape(lower_camel(case["name"])), case["value"]))
        out.append("}")
        self.nested(target, enum, out)

    def emit_members(self, out, entry, taken, own, verified):
        """The properties and the methods of a class or of a structure, the fields left out (a
        structure of Swift has them as they are). `taken` holds the members of the classes it
        derives from — what each is, by its name and arguments — and `own` is given the ones
        written here."""
        written = set()
        for found in entry.get("properties", []):
            if "field" in found["getter"]["cpp"] and (entry["kind"] == "struct" or entry.get("record")):
                continue
            written.update(self.emit_property(out, entry, found, taken, own, verified))
        for operation in entry.get("methods", []):
            if "field" in operation["cpp"] and (entry["kind"] == "struct" or entry.get("record")):
                continue
            method = self.overridable(entry, operation)
            written.add(method["name"] if method else None)
            self.emit_method(out, entry, operation, taken, own, verified, method)
        # What the library calls and no code outside the class does (`draw`): a method all the same,
        # for a class derived from this one to override.
        for method in self.methods_of(entry["name"]):
            if method["name"] not in written:
                self.emit_method(out, entry, dict(method, static=False, const=method["cpp"]["const"]), taken, own, verified, method)

    def own_member(self, out, entry, member, written, static, taken, own):
        """How a member of a class is declared next to the ones of the classes it derives from:
        ("override ", its name) when a base class declares the same, and the name said with the
        class when a base class has another thing by it — C++ hides the name of the base class,
        Swift has one member of a name for a class and the ones derived from it."""
        name = member[1]
        previous = taken.get(member)
        own[member] = written
        if name in OWN_MEMBERS:
            out.append("    /// (`%s` of %s: the name alone is what this module keeps the %s by.)" % (name, entry["name"], entry["name"]))
            return "", lower_camel(entry["name"]) + name[:1].upper() + name[1:]
        if previous is None:
            return "", name
        if previous == written and not static:
            return "override ", name
        out.append("    /// (`%s` of %s: the name alone is the one of a class it derives from.)" % (name, entry["name"]))
        return "", lower_camel(entry["name"]) + name[:1].upper() + name[1:]

    def overridable(self, entry, operation):
        """The method of the table of a class a caller derives from that an operation of the
        class is: one the library calls, and a class of Swift derived from it overrides."""
        for method in self.methods_of(entry["name"]) if not operation.get("static") else []:
            if method["cpp"]["name"] == operation["cpp"].get("name") and method["cpp"]["signature"] == operation["cpp"].get("signature"):
                return method
        return None

    @staticmethod
    def of_the_actor(entry, operation):
        """The attribute of an operation of a structure that is given an object of the library, or
        gives one: a structure is of no actor and the objects are of the main one, so this is
        called there — `event.location(in: view)`."""
        objects = [found for found in [operation["returns"]] + [p["type"] for p in operation["parameters"]] if "class" in found]
        return ["    @MainActor"] if entry["kind"] == "struct" and objects else []

    def emit_method(self, out, entry, operation, taken, own, verified, method=None):
        """A method. `method`: the one of the table of the class it is — the library calls it, so
        a class derived from this one overrides it, and what is written here is the method of the
        library itself, the rest of the work of such a class (`super`)."""
        where = "%s.%s" % (entry["name"], operation["name"])
        static = operation["static"]
        signature, key = self.signature(operation, "static" if static else "method", where, entry["name"])
        returns = operation["returns"]
        arrow = "" if returns["kind"] == "void" else " -> %s" % self.swift_type(returns, where)
        names = {parameter["name"]: escape(parameter["name"]) for parameter in operation["parameters"]}
        named = self.named(entry["name"], operation)
        if named and named[0] == "init":
            # A function of the type that makes one is a constructor in Swift where the rules say so:
            # `AffineTransform(rotationAngle: 0.5)`.
            if not static or returns.get("name", returns.get("class")) != entry["name"] or entry["kind"] not in ("struct", "value"):
                stop("%s: the rules name it a constructor in Swift, and it is no function of a structure or of a value "
                     "that returns one" % where)
            lines = self.call(operation, None, names, where)
            out.extend(doc(operation["doc"], "    "))
            out.extend(self.of_the_actor(entry, operation))
            out.append("    public init%s {" % signature)
            out.append("        _ = Runtime.verified")
            out.extend("        " + line for line in lines[:-1])
            out.append("        self = %s" % lines[-1][len("return "):])
            out.append("    }")
            out.append("")
            return
        out.extend(doc(operation["doc"], "    "))
        if named and named[2]:
            # What takes nothing and gives a value is read as a property where the rules say so:
            # `Rect.zero`, `stack.arrangedSubviews`, `override var canBecomeFocused: Bool`.
            swift_type = self.swift_type(returns, where)
            words, name = self.own_member(out, entry, ("static var" if static else "var", named[0], ""), swift_type, static, taken, own)
            declared = "%s%svar %s: %s" % (words, "static " if static else "", escape(name), swift_type)
        else:
            member = ("static func" if static else "func", named[0] if named else operation["name"], key)
            words, name = self.own_member(out, entry, member, arrow, static, taken, own)
            words += "static " if static else "mutating " if self.changes(entry, operation) else ""
            if returns["kind"] != "void" and not static and not operation["const"]:
                out.append("    @discardableResult")
            declared = "%sfunc %s%s%s" % (words, escape(name), signature, arrow)
        out.extend(self.of_the_actor(entry, operation))
        out.append("    %s %s {" % ("open" if method else "public", declared))
        if verified or static:
            out.append("        _ = Runtime.verified")
        if method and "base" not in method:
            out.append("        fatalError(\"%s: %s has no %s of its own — a class derived from it overrides it\")" % (self.library, entry["name"], name))
        else:
            called = method["base"] if method else operation
            out.extend("        " + line for line in self.call(called, self.receiver(entry, operation), names, where))
        out.append("    }")
        out.append("")

    def emit_property(self, out, entry, found, taken, own, verified):
        """A property, and the names of the methods of the table of the class it is made of. One the
        library itself writes (`isHighlighted` of a control under a press) is overridden by a class
        derived from this one, as a property of UIKit is — `override var isHighlighted: Bool {
        didSet { … } }` —, and what is written here is the property of the library itself."""
        where = "%s.%s" % (entry["name"], found["name"])
        swift_type = self.swift_type(found["type"], where)
        getter, setter = found["getter"], found["setter"]
        static = getter["static"]
        methods = [self.overridable(entry, accessor) if accessor else None for accessor in (getter, setter)]
        if any(method and "base" not in method for method in methods):
            stop("%s: a property the class has no accessors of its own for has no form in Swift yet" % where)
        read, write = [method["base"] if method else accessor for method, accessor in zip(methods, (getter, setter))]
        out.extend(doc(found["doc"], "    "))
        member = ("static var" if static else "var", self.property_name(found), "")
        words, name = self.own_member(out, entry, member, swift_type + (" { get set }" if setter else ""), static, taken, own)
        words += "static " if static else ""
        check = ["_ = Runtime.verified"] if verified or static else []
        lines = check + self.call(read, self.receiver(entry, getter), {}, where)
        out.append("    %s %svar %s: %s {" % ("open" if any(methods) else "public", words, escape(name), swift_type))
        if setter:
            parameter = setter["parameters"][0]["name"]
            out.append("        get {")
            out.extend("            " + line for line in lines)
            out.append("        }")
            # What stands for an object of the library is not changed by what is set through it,
            # and neither is a value by a setter that is const for it (the root view of a Window).
            fixed = not static and (entry["kind"] in ("part", "borrowed") or
                                    entry["kind"] in ("struct", "value") and not self.changes(entry, setter))
            out.append("        %sset {" % ("nonmutating " if fixed else ""))
            out.extend("            " + line for line in check + self.call(write, self.receiver(entry, setter), {parameter: "newValue"}, where))
            out.append("        }")
        else:
            out.extend("        " + line for line in lines)
        out.append("    }")
        out.append("")
        return [method["name"] for method in methods if method]

    def emit_constructor(self, out, entry, operation, words, assign, verified, after=()):
        """A constructor: the call that makes the thing, `assign` — what is done with it — and
        the statements `after` it."""
        where = "%s.init" % entry["name"]
        signature, key = self.signature(operation, "constructor", where, entry["name"])
        names = {parameter["name"]: escape(parameter["name"]) for parameter in operation["parameters"]}
        protocol = self.derived_from(entry["name"]) if entry["kind"] == "object" else None
        returns = {"kind": "struct", "name": entry["name"]} if entry["kind"] == "struct" else \
            {"kind": "peer", "begin": protocol["peer"]["begin"]} if protocol else {"kind": "reference"}
        lines = self.call(dict(operation, returns=returns), None, names, where)
        if not lines[-1].startswith("return "):
            stop("%s: the call of a constructor is not what this generator expects (%s)" % (where, lines[-1]))
        out.extend(doc(operation["doc"], "    "))
        out.extend(self.of_the_actor(entry, operation))
        out.append("    public %sinit%s {" % (words, signature))
        if verified:
            out.append("        _ = Runtime.verified")
        out.extend("        " + line for line in lines[:-1])
        out.append("        " + assign % lines[-1][len("return "):])
        out.extend("        " + line for line in after)
        out.append("    }")
        out.append("")
        return key

    def emit_struct(self, target, struct):
        where = struct["name"]
        if any(field["name"] == "bridged" for field in struct["fields"]):
            stop("%s: the field 'bridged' has the name this generator gives the structure of the C ABI" % where)
        name = self.names[struct["name"]]
        out = []
        out.extend(doc(struct["doc"]))
        out.append("public struct %s: Hashable, Sendable {" % self.declared(struct))
        for field in struct["fields"]:
            out.extend(doc(field["doc"], "    "))
            out.append("    public var %s: %s" % (escape(field["name"]), self.swift_type(field["type"], where)))
        out.append("")
        out.append("    /// As the library makes it when nothing is said.")
        out.append("    public init() {")
        out.append("        self = Self.initial")
        out.append("    }")
        out.append("")
        out.append("    private static let initial: %s = {" % name)
        out.append("        let made = %s(bridging: %s())" % (name, struct["default"]))
        out.append("        Runtime.check()")
        out.append("        return made")
        out.append("    }()")
        out.append("")
        # The constructor of the fields. One the library declares with the same arguments is this
        # one: it gives it the default values of its arguments.
        memberwise = ",".join("%s:%s" % (f["name"], self.swift_type(f["type"], where)) for f in struct["fields"])
        defaults = {}
        for operation in struct.get("constructors", []):
            if self.signature(operation, "constructor", where, struct["name"])[1] == memberwise:
                defaults = {p["name"]: self.default(p, where) for p in operation["parameters"]}
        parameters = ", ".join("%s: %s%s" % (escape(f["name"]), self.swift_type(f["type"], where),
                                             " = " + defaults[f["name"]] if defaults.get(f["name"]) else "") for f in struct["fields"])
        out.append("    public init(%s) {" % parameters)
        for field in struct["fields"]:
            out.append("        self.%s = %s" % (escape(field["name"]), escape(field["name"])))
        out.append("    }")
        out.append("")
        keys = {memberwise}
        for operation in struct.get("constructors", []):
            key = self.signature(operation, "constructor", where, struct["name"])[1]
            if key not in keys:
                keys.add(self.emit_constructor(out, struct, operation, "", "self = %s", True))
        # The other names the library gives a field (`r` of a color for `x` of a vector).
        for field in struct["fields"]:
            for alias in field.get("aliases", []):
                out.append("    public var %s: %s {" % (escape(alias), self.swift_type(field["type"], where)))
                out.append("        get { %s }" % escape(field["name"]))
                out.append("        set { %s = newValue }" % escape(field["name"]))
                out.append("    }")
                out.append("")
        self.emit_constants(out, struct, False)
        self.emit_members(out, struct, {}, {}, True)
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
        self.nested(target, struct, out)

    def emit_imported_struct(self, out, struct, imported):
        """A structure of another library is declared by the module of that library; how it
        crosses the border of the C ABI is written here again, over its fields, for the calls of
        this module (what the other module has for it is its own)."""
        where, name = struct["name"], self.names[struct["name"]]
        out.append("extension %s {" % name)
        out.append("    internal init(bridging bridged: %s) {" % struct["cName"])
        fields = ", ".join("%s: %s" % (escape(f["name"]), self.from_c(f["type"], "bridged.%s" % escape(f["name"]), where)) for f in struct["fields"])
        out.append("        self.init(%s)" % fields)
        out.append("    }")
        out.append("")
        out.append("    internal var bridged: %s {" % struct["cName"])
        fields = ", ".join("%s: %s" % (escape(f["name"]), self.to_c(f["type"], escape(f["name"]), where)) for f in struct["fields"])
        out.append("        %s(%s)" % (struct["cName"], fields))
        out.append("    }")
        out.append("}")
        out.append("")

    def emit_handles(self, out):
        """A handle is a structure of its number. What every handle of the library has is a
        protocol: code written over the module — the fields of a script, a table keyed by a
        handle — takes any of them by it."""
        number = self.handle_number
        out.append("/// A handle of %s: a number that names a thing the library keeps — the type says which kind" % self.library)
        out.append("/// of thing. The number 0 names nothing.")
        out.append("public protocol Handle: Hashable, Sendable {")
        out.append("    /// The number of the handle, to tell handles apart: for a log, for a save file.")
        out.append("    var id: %s { get }" % number)
        out.append("    /// A handle that names nothing.")
        out.append("    init()")
        out.append("    /// For the sources of the module: the handle of a number the library gave.")
        out.append("    init(_bridging id: %s)" % number)
        out.append("    /// For the sources of the module: the text constants the library gave the type, by their")
        out.append("    /// names there.")
        out.append("    static var _constants: [String: String] { get }")
        out.append("}")
        out.append("")
        out.append("extension Handle {")
        out.append("    /// Whether the handle names something.")
        out.append("    public var isValid: Bool {")
        out.append("        id != 0")
        out.append("    }")
        out.append("")
        out.append("    internal init(bridging id: %s) {" % number)
        out.append("        self.init(_bridging: id)")
        out.append("    }")
        out.append("")
        out.append("    internal var bridged: %s {" % number)
        out.append("        id")
        out.append("    }")
        out.append("}")
        out.append("")
        for handle in self.d["handles"]:
            name = handle["name"]
            out.extend(doc(handle["doc"]))
            out.append("public struct %s: Handle {" % name)
            if handle["constructible"]:
                out.append("    public var id: %s" % number)
            else:
                out.append("    /// A handle of this type is given by the library, not made from a number.")
                out.append("    public let id: %s" % number)
            out.append("")
            out.append("    public init() {")
            out.append("        id = 0")
            out.append("    }")
            out.append("")
            if handle["constructible"]:
                out.append("    public init(id: %s) {" % number)
                out.append("        self.id = id")
                out.append("    }")
                out.append("")
            out.append("    public init(_bridging id: %s) {" % number)
            out.append("        self.id = id")
            out.append("    }")
            for constant in handle["constants"]:
                out.append("")
                out.extend(doc(constant["doc"], "    "))
                out.append("    public static let %s = \"%s\"" % (escape(lower_camel(constant["name"])), constant["value"]))
            out.append("")
            constants = ", ".join("\"%s\": \"%s\"" % (constant["name"], constant["value"]) for constant in handle["constants"])
            out.append("    public static var _constants: [String: String] {")
            out.append("        [%s]" % (constants or ":"))
            out.append("    }")
            out.append("}")
            out.append("")

    def emit_namespace(self, out, namespace):
        """A namespace of functions: an enum without cases, its functions static."""
        out.extend(doc(namespace["doc"]))
        out.append("public enum %s {" % namespace["name"])
        self.emit_constants(out, namespace, False)
        for operation in namespace["functions"]:
            where = "%s.%s" % (namespace["name"], operation["name"])
            signature, _ = self.signature(operation, "namespace", where, namespace["name"])
            named = self.named(namespace["name"], operation)
            if named and named[2]:
                stop("%s: the rules name it a property in Swift, and a function of a namespace is a function there" % where)
            returns = operation["returns"]
            arrow = "" if returns["kind"] == "void" else " -> %s" % self.swift_type(returns, where)
            names = {parameter["name"]: escape(parameter["name"]) for parameter in operation["parameters"]}
            out.extend(doc(operation["doc"], "    "))
            asks = operation["name"].startswith(("get", "is", "has", "find"))
            # A function of any thread belongs to no actor; every other one to the main actor.
            attributes = ([] if operation.get("thread") == "any" else ["@MainActor"]) + \
                ([] if returns["kind"] == "void" or asks else ["@discardableResult"])
            if attributes:
                out.append("    " + " ".join(attributes))
            out.append("    public static func %s%s%s {" % (escape(named[0] if named else operation["name"]), signature, arrow))
            out.append("        _ = Runtime.verified")
            out.extend("        " + line for line in self.call(operation, None, names, where))
            out.append("    }")
            out.append("")
        if out[-1] == "":
            out.pop()
        out.append("}")
        out.append("")

    def crossing(self, parameters, returns, where, labels=None):
        """How a function the library calls with these parameters reaches Swift (a Crossing).
        `labels`: the label each argument of the call of Swift is written with, none without."""
        crossing = Crossing()
        names, there, setup, arguments, finish = crossing.names, crossing.there, crossing.setup, crossing.arguments, crossing.finish
        if any(found.get("optional") for found in [returns] + [parameter["type"] for parameter in parameters]):
            stop("%s: a function the library calls with a value that may be absent has no form in Swift yet" % where)
        for parameter in parameters:
            described, name, kind = parameter["type"], parameter["name"], parameter["type"]["kind"]
            names.append(name)
            if parameter.get("access") == "inout":
                there.append(name)
                if kind == "value" and self.is_record(described["class"]):
                    setup.append("var %sValue = %s(reading: %s)" % (name, self.names[described["class"]], name))
                    finish.append("%sValue.write(to: %s)" % (name, name))
                elif kind == "value":
                    stop("%s: a function the library calls to change a value kept behind a reference has no form in Swift yet" % where)
                else:
                    setup.append("var %sValue = %s" % (name, self.from_c(described, "%s.pointee" % name, where)))
                    finish.append("%s.pointee = %s" % (name, self.to_c(described, "%sValue" % name, where)))
                arguments.append("&%sValue" % name)
            elif kind in ("object", "value", "borrowed"):
                if described.get("nullable"):
                    arguments.append("%s.map { %s }" % (name, self.lent(described, "$0", where)))
                else:
                    there.append(name)
                    arguments.append(self.lent(described, name, where))
            elif kind == "string":
                names.append("%s_length" % name)
                arguments.append("Runtime.text(lent: %s, %s_length)" % (name, name))
            elif kind == "list":
                item = described["of"]
                if item["kind"] == "string":
                    made = "Runtime.text(lent: $0.bytes, $0.length)"
                elif item["kind"] in ("object", "value"):
                    made = self.lent(item, "Runtime.owned($0)", where)
                else:
                    made = self.from_c(item, "$0", where)
                names.append("%s_count" % name)
                arguments.append("Runtime.list(lent: %s, %s_count) { %s }" % (name, name, made))
            else:
                arguments.append(self.from_c(described, name, where))
        if labels:
            crossing.arguments = ["%s: %s" % (escape(label), argument) if label else argument for label, argument in zip(labels, arguments)]
        # What the function answers when it was called with nothing to call, and what it returns.
        kind = returns["kind"]
        if kind == "void":
            pass
        elif kind == "string":
            crossing.fallback, crossing.made, crossing.unchecked = " %s()" % self.string, "Runtime.string(result)", True
        elif kind == "object":
            retain = self.root(returns["class"])["lifetime"]["retain"]
            crossing.fallback, crossing.unchecked = " nil", True
            crossing.made = "result.flatMap { %s($0.handle) }" % retain if returns.get("nullable") else "%s(result.handle)" % retain
        elif kind == "token":
            crossing.fallback, crossing.made, crossing.unchecked = " nil", "result", True
        elif kind == "bool":
            crossing.fallback, crossing.made = " false", "result"
        elif kind in C_NUMBERS:
            crossing.fallback, crossing.made = " 0", self.to_c(returns, "result", where)
        elif kind in ("enum", "handle"):
            crossing.fallback, crossing.made = " 0", self.to_c(returns, "result", where)
        elif kind == "struct":
            crossing.fallback, crossing.made = " %s()" % self.structs[returns["name"]]["cName"], self.to_c(returns, "result", where)
        else:
            stop("%s: a function the library calls for a value of the kind '%s' has no form in Swift yet" % (where, kind))
        return crossing

    def emit_callback(self, out, callback):
        """The functions that make the callback of the C ABI from a closure."""
        where = callback["cName"]
        closure = self.closure_type(callback, where)
        crossing = self.crossing(callback["parameters"], callback["returns"], where)
        made, unchecked = crossing.made, crossing.unchecked
        body = list(crossing.setup)
        body.append("%skept.body(%s)" % ("let result = " if made else "", ", ".join(crossing.arguments)))
        body.extend(crossing.finish)
        if made:
            body.append("return Unchecked(%s)" % made if unchecked else "return %s" % made)
        invoke = [
            "{ %s in" % ", ".join(["context"] + crossing.names),
            "    guard %s else { return%s }" % (", ".join("let " + name for name in ["context"] + crossing.there), crossing.fallback),
            "    let kept = Unmanaged<Kept<%s>>.fromOpaque(context).takeUnretainedValue()" % closure,
        ]
        if callback.get("thread") == "worker":
            # Called where the library runs it: nothing of the main actor is assumed.
            if made:
                stop("%s: a callback of a worker thread that returns a value has no form in Swift yet" % where)
            invoke.extend("    " + line for line in body)
        else:
            invoke.append("    %sMainActor.assumeIsolated {" % ("return " if made else ""))
            invoke.extend("        " + line for line in body)
            invoke.append("    }%s" % (".value" if unchecked else ""))
        invoke.append("}")
        # The function that makes the callback gives its closure the actor it has itself: one
        # the library calls on a worker thread is made by a function of no actor, or the first
        # call would stop the program — the closure would look for the main thread.
        actor = [] if callback.get("thread") == "worker" else ["@MainActor"]
        if callback["lifetime"] == "retained":
            out.append("/// The callback the library keeps for a closure: the closure is held until the library lets")
            out.append("/// the callback go.")
            out.extend(actor)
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
            out.extend(actor)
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

    @staticmethod
    def methods_table(protocol):
        return "tableOf%sMethods" % protocol["name"]

    def emit_table(self, out, protocol):
        """The table of the C ABI of a class a caller derives from: each of its functions calls
        the method of the object of Swift that owns the object of the library, or writes its
        property. One table serves every class derived from it: a method of a `Control` is called
        of an object of a class derived from it alone."""
        name = protocol["class"]
        entry = self.classes[name]
        if not protocol.get("object"):
            stop("%s: a class a caller derives from whose methods are not given the object has no form in Swift yet" % name)
        if entry.get("thread") == "any":
            stop("%s: a class a caller derives from that is used on any thread has no form in Swift yet" % name)
        table = self.methods_table(protocol)
        out.append("/// The methods of a %s of a class of Swift as the C ABI has them: each calls the method of the" % name)
        out.append("/// object of Swift that owns the %s. One table for every such class, kept for the life of the" % name)
        out.append("/// program.")
        out.append("@MainActor")
        out.append("private let %s: UnsafeMutablePointer<%s> = {" % (table, protocol["cName"]))
        out.append("    let table = UnsafeMutablePointer<%s>.allocate(capacity: 1)" % protocol["cName"])
        out.append("    table.initialize(to: make%s())" % protocol["cName"])
        out.append("    return table")
        out.append("}()")
        out.append("")
        # A function of the main actor, not a closure in place: the functions of the table are then
        # of the main actor too, and what they are given stays where it is.
        out.append("@MainActor")
        out.append("private func make%s() -> %s {" % (protocol["cName"], protocol["cName"]))
        out.append("    var table = %s()" % protocol["cName"])
        for method in protocol["methods"]:
            of = method["class"]
            where = "%s.%s" % (of, method["name"])
            operation = dict(method, static=False)
            found, accessor = self.accessed(method) or (None, None)
            crossing = self.crossing(method["parameters"], method["returns"], where,
                                     labels=None if found else self.labels(operation, "method", of))
            made, unchecked = crossing.made, crossing.unchecked
            named = self.named(of, operation)
            if found:
                called = escape(self.property_name(found)) + (" = %s" % crossing.arguments[0] if accessor == "setter" else "")
            else:
                called = escape(named[0] if named else method["name"])
                called += "" if named and named[2] else "(%s)" % ", ".join(crossing.arguments)
            body = list(crossing.setup)
            body.append("%sobject.%s" % ("let result = " if made else "", called))
            body.extend(crossing.finish)
            if made:
                body.append("return Unchecked(%s)" % made if unchecked else "return %s" % made)
            # The reference of the object of the library is not looked at: the object of Swift is it.
            out.append("    table.%s = { %s in" % (escape(method["cName"]), ", ".join(["context", "_"] + crossing.names)))
            out.append("        guard %s else { return%s }" % (", ".join("let " + name_ for name_ in ["context"] + crossing.there), crossing.fallback))
            out.append("        let object = Unmanaged<%s>.fromOpaque(context).takeUnretainedValue()" % of)
            out.append("        %sMainActor.assumeIsolated {" % ("return " if made else ""))
            out.extend("            " + line for line in body)
            out.append("        }%s" % (".value" if unchecked else ""))
            out.append("    }")
        out.append("    return table")
        out.append("}")
        out.append("")

    def members_of_ancestors(self, entry, members):
        """The members of the classes a class derives from, the nearest declaration of each."""
        taken = {}
        for ancestor in reversed(self.ancestors(entry["name"])):
            taken.update(members[ancestor["name"]])
        return taken

    def emit_parts(self, out, entry):
        """The parts of an object: each a property that gives the part of this object."""
        for part in entry.get("parts", []):
            out.extend(doc(part["doc"], "    "))
            out.append("    public var %s: %s {" % (escape(part["name"]), self.names[part["class"]]))
            out.append("        %s(owner: self)" % self.names[part["class"]])
            out.append("    }")
            out.append("")

    def emit_record(self, target, entry):
        """A value whose fields are all of it: a structure of Swift with the fields. It crosses
        the border as a copy behind a reference — made, written field by field and released
        around a call, read field by field after one."""
        name, where = self.names[entry["name"]], entry["name"]
        lifetime = entry["lifetime"]
        operations = {operation["cName"]: operation for operation in self.operations_of(entry)}
        handle = Passed()
        handle.arguments = ["handle"]
        default = [operation for operation in entry["constructors"] if not operation["parameters"]]
        if not default:
            stop("%s: a value with fields is made without arguments first, and the library declares no such constructor" % where)
        out = []
        out.extend(doc(entry["doc"]))
        out.append("@MainActor")
        out.append("public struct %s {" % self.declared(entry))
        for field in entry["fields"]:
            out.extend(doc(field["doc"], "    "))
            if not field["getter"]:
                out.append("    /// (Set here and never read back: a value the library gave has none.)")
            out.append("    public var %s: %s" % (escape(field["name"]), self.swift_type(field["type"], where)))
        out.append("")
        out.append("    /// As the library makes it when nothing is said.")
        out.append("    public init() {")
        out.append("        _ = Runtime.verified")
        out.append("        self.init(taking: Runtime.owned(%s()))" % default[0]["cName"])
        out.append("    }")
        out.append("")
        for operation in entry["constructors"]:
            if operation["parameters"]:
                self.emit_constructor(out, entry, operation, "", "self.init(taking: %s)", True)
        out.append("    /// The value behind a reference of the C ABI the caller owns: read, and the reference let go.")
        out.append("    internal init(taking handle: OpaquePointer) {")
        out.append("        self.init(reading: handle)")
        out.append("        %s(handle)" % lifetime["release"])
        out.append("    }")
        out.append("")
        out.append("    /// The value behind a reference of the C ABI that stays with its owner.")
        out.append("    internal init(reading handle: OpaquePointer) {")
        for field in entry["fields"]:
            written = escape(field["name"])
            if not field["getter"]:
                out.append("        self.%s = nil" % written)
                continue
            lines = self.call(operations[field["getter"]], handle, {}, "%s.%s" % (where, field["name"]))
            lines[-1] = "self.%s = %s" % (written, lines[-1][len("return "):])
            if len(lines) == 1:
                out.append("        " + lines[0])
            else:
                out.append("        do {")
                out.extend("            " + line for line in lines)
                out.append("        }")
        out.append("    }")
        out.append("")
        out.append("    /// A copy in the form of the C ABI: the caller lets it go (%s)." % lifetime["release"])
        out.append("    internal func bridged() -> OpaquePointer {")
        out.append("        let handle = Runtime.owned(%s())" % default[0]["cName"])
        out.append("        write(to: handle)")
        out.append("        return handle")
        out.append("    }")
        out.append("")
        out.append("    /// Writes the fields into a value of the C ABI.")
        out.append("    internal func write(to handle: OpaquePointer) {")
        for field in entry["fields"]:
            if not field["setter"]:
                stop("%s.%s: a field of a value that is read and not written has no form in Swift" % (where, field["name"]))
            setter = operations[field["setter"]]
            names = {setter["parameters"][0]["name"]: "self." + escape(field["name"])}
            out.extend("        " + line for line in self.call(setter, handle, names, "%s.%s" % (where, field["name"])))
        out.append("    }")
        out.append("")
        self.emit_constants(out, entry, True)
        self.emit_members(out, entry, {}, {}, False)
        if out[-1] == "":
            out.pop()
        out.append("}")
        self.nested(target, entry, out)

    def emit_value(self, target, entry):
        """A value the library keeps behind a reference: a structure of Swift that holds the
        reference, and copies the value before it changes one another holds too."""
        name = self.names[entry["name"]]
        lifetime = entry["lifetime"]
        out = []
        out.extend(doc(entry["doc"]))
        if entry.get("unique"):
            # A value the library forbids the copy of has one owner: an object of Swift, which
            # lets it go when the last reference to the object is gone.
            out.append("@MainActor")
            out.append("public final class %s {" % self.declared(entry))
            out.append("    /// The reference of the C ABI to the value.")
            out.append("    internal let handle: OpaquePointer")
            out.append("")
            out.append("    /// Takes a reference the caller owns: the object lets it go.")
            out.append("    internal init(owning handle: OpaquePointer) {")
            out.append("        _ = Runtime.verified")
            out.append("        self.handle = handle")
            out.append("    }")
            out.append("")
            out.append("    isolated deinit {")
            out.append("        %s(handle)" % lifetime["release"])
            out.append("    }")
            out.append("")
            out.append("    /// The reference to change the value through: the one there is.")
            out.append("    internal func unique() -> OpaquePointer {")
            out.append("        handle")
            out.append("    }")
            out.append("")
            for operation in entry["constructors"]:
                self.emit_constructor(out, entry, operation, "convenience ", "self.init(owning: %s)", True)
            self.emit_constants(out, entry, True)
            self.emit_members(out, entry, {}, {}, False)
            if out[-1] == "":
                out.pop()
            out.append("}")
            self.nested(target, entry, out)
            return
        out.append("@MainActor")
        out.append("public struct %s {" % self.declared(entry))
        out.append("    private var box: Owned")
        out.append("")
        out.append("    /// The reference of the C ABI to the value.")
        out.append("    internal var handle: OpaquePointer {")
        out.append("        box.handle")
        out.append("    }")
        out.append("")
        out.append("    /// Takes a reference the caller owns: the value lets it go.")
        out.append("    internal init(owning handle: OpaquePointer) {")
        out.append("        _ = Runtime.verified")
        out.append("        box = Owned(handle, %s)" % lifetime["release"])
        out.append("    }")
        out.append("")
        out.append("    /// The reference to change the value through: to a copy of its own when another holds the same.")
        out.append("    internal mutating func unique() -> OpaquePointer {")
        out.append("        if !isKnownUniquelyReferenced(&box) {")
        out.append("            box = Owned(Runtime.owned(%s(box.handle)), %s)" % (lifetime["copy"], lifetime["release"]))
        out.append("        }")
        out.append("        return box.handle")
        out.append("    }")
        out.append("")
        for operation in entry["constructors"]:
            self.emit_constructor(out, entry, operation, "", "self.init(owning: %s)", True)
        self.emit_constants(out, entry, True)
        self.emit_members(out, entry, {}, {}, False)
        if out[-1] == "":
            out.pop()
        out.append("}")
        self.nested(target, entry, out)

    def emit_part(self, target, entry):
        """A part of an object: the object, and what the part of it does."""
        owner = self.classes[entry["owner"]]
        out = []
        out.extend(doc(entry["doc"]))
        out.append("@MainActor")
        out.append("public struct %s {" % self.declared(entry))
        out.append("    /// The %s this is a part of (its `%s`)." % (owner["name"], entry["accessor"]))
        out.append("    public let owner: %s" % self.names[owner["name"]])
        out.append("")
        out.append("    internal init(owner: %s) {" % self.names[owner["name"]])
        out.append("        self.owner = owner")
        out.append("    }")
        out.append("")
        self.emit_parts(out, entry)
        self.emit_constants(out, entry, True)
        self.emit_members(out, entry, {}, {}, False)
        if out[-1] == "":
            out.pop()
        out.append("}")
        self.nested(target, entry, out)

    def emit_borrowed(self, target, entry):
        """An object the library owns and lends: its address. A call through one whose owner is
        gone is an error of the call."""
        out = []
        out.extend(doc(entry["doc"]))
        # One a callback of a worker thread is given is used on that thread: it is of no actor.
        isolated = entry.get("thread") != "any"
        if isolated:
            out.append("@MainActor")
        # Two of them are equal when they are one object of the library: its address says so,
        # kept as a number, which is of no actor.
        of_no_actor = "nonisolated " if isolated else ""
        out.append("public struct %s: Hashable {" % self.declared(entry))
        out.append("    /// The address the library knows the object by. For the host of the interface.")
        out.append("    @_spi(Host) public let handle: OpaquePointer")
        out.append("    private %slet objectIdentity: UInt" % of_no_actor)
        out.append("")
        out.append("    /// The object at an address the library gave: it stays the library's.")
        out.append("    @_spi(Host) public init(lent handle: OpaquePointer) {")
        out.append("        _ = Runtime.verified")
        out.append("        self.handle = handle")
        out.append("        objectIdentity = UInt(bitPattern: handle)")
        out.append("    }")
        out.append("")
        out.append("    /// Whether the two are the same object of the library.")
        out.append("    public %sstatic func == (left: %s, right: %s) -> Bool {" % ((of_no_actor,) + (self.names[entry["name"]],) * 2))
        out.append("        left.objectIdentity == right.objectIdentity")
        out.append("    }")
        out.append("")
        out.append("    public %sfunc hash(into hasher: inout Hasher) {" % of_no_actor)
        out.append("        hasher.combine(objectIdentity)")
        out.append("    }")
        out.append("")
        self.emit_parts(out, entry)
        self.emit_constants(out, entry, isolated)
        self.emit_members(out, entry, {}, {}, False)
        if out[-1] == "":
            out.pop()
        out.append("}")
        self.nested(target, entry, out)

    def emit_object(self, out, entry, members):
        """A class of the library. Of a hierarchy the library alone makes the objects of, a Swift
        object is one reference to an object of it. Of a class a caller derives from, and of the
        classes derived from that, an object made in Swift owns the object of the library — it is
        the object, for as long as either is used — and one the library made is a reference."""
        name, base = entry["name"], entry["base"]
        root = self.root(name)
        protocol = self.derived_from(name)
        taken = self.members_of_ancestors(entry, members)
        own = {}
        lifetime = root["lifetime"]
        out.extend(doc(entry["doc"]))
        if protocol and not base:
            if entry["doc"]:
                out.append("///")
            out.append("/// A %s of one's own is a class derived from this one, or from any class derived from it: it" % name)
            out.append("/// overrides the methods the library calls, and `super` is the rest of their work.")
        out.append("@MainActor")
        out.append("%s class %s%s {" % ("open" if protocol else "public", name, ": " + base if base else ""))
        # What every constructor of the first class of a hierarchy does once the reference is there.
        made = []
        if not base:
            out.append("    /// The reference of the C ABI to the object of the library (PandaUI/bindings: CPandaUI/Host.hpp turns")
            out.append("    /// it into the view of the library). For the host of the interface.")
            out.append("    @_spi(Host) public let handle: OpaquePointer")
            out.append("    /// The same number for every object of Swift that stands for the same object of the library.")
            out.append("    private nonisolated let objectIdentity: UInt64")
            if protocol:
                out.append("    /// Whether the object of the library is this object's own: made with it, and gone with it. Any")
                out.append("    /// other is an object the library made, and this object one reference to it.")
                out.append("    private let isPeer: Bool")
            out.append("")
            out.append("    /// Takes a reference the caller owns: the object releases it.")
            out.append("    @_spi(Host) public init(owning handle: OpaquePointer) {")
            out.append("        _ = Runtime.verified")
            out.append("        self.handle = handle")
            out.append("        objectIdentity = %s(handle)" % lifetime["identity"])
            if protocol:
                out.append("        isPeer = false")
            out.append("    }")
            out.append("")
            made = ["objectIdentity = %s(handle)" % lifetime["identity"]]
            if protocol:
                peer = protocol["peer"]
                made += ["isPeer = true", "attach(%s.self)" % name]
                out.append("    /// For the constructors of the classes of this module: takes the object of the library a")
                out.append("    /// constructor of `made` has just made for this object to own (`Runtime.peer`).")
                out.append("    @_spi(Host) public init(peer handle: OpaquePointer, of made: %s.Type) {" % name)
                out.append("        self.handle = handle")
                out.append("        objectIdentity = %s(handle)" % lifetime["identity"])
                out.append("        isPeer = true")
                out.append("        attach(made)")
                out.append("    }")
                out.append("")
                out.append("    /// Names this object as the one that owns the object of the library: what the library holds")
                out.append("    /// of the one it holds of the other. An object of a class derived from the one whose")
                out.append("    /// constructor made it has methods of its own for the library to call.")
                out.append("    private func attach(_ made: %s.Type) {" % name)
                out.append("        let table: UnsafePointer<%s>? = type(of: self) == made ? nil : UnsafePointer(%s)" % (
                    protocol["cName"], self.methods_table(protocol)))
                out.append("        %s(handle, table, Unmanaged.passUnretained(self).toOpaque(), Runtime.retain, Runtime.release)" % peer["attach"])
                out.append("        Runtime.check()")
                out.append("    }")
                out.append("")
                out.append("    isolated deinit {")
                out.append("        if isPeer {")
                out.append("            %s(handle)" % peer["destroy"])
                out.append("            Runtime.check()")
                out.append("        } else {")
                out.append("            %s(handle)" % lifetime["release"])
                out.append("        }")
                out.append("    }")
            else:
                out.append("    isolated deinit {")
                out.append("        %s(handle)" % lifetime["release"])
                out.append("    }")
            out.append("")
            out.append("    /// One more reference to the object, for the host to own: released there, once, by")
            out.append("    /// %s." % lifetime["release"])
            out.append("    @_spi(Host) public func retainedHandle() -> OpaquePointer {")
            out.append("        Runtime.owned(%s(handle))" % lifetime["retain"])
            out.append("    }")
            out.append("")
        else:
            out.append("    @_spi(Host) public override init(owning handle: OpaquePointer) {")
            out.append("        super.init(owning: handle)")
            out.append("    }")
            out.append("")
            if protocol:
                out.append("    @_spi(Host) public override init(peer handle: OpaquePointer, of made: %s.Type) {" % root["name"])
                out.append("        super.init(peer: handle, of: made)")
                out.append("    }")
                out.append("")
        for operation in entry["constructors"]:
            key = self.signature(operation, "constructor", "%s.init" % name, name)[1]
            words = "override " if ("init", "", key) in taken else ""
            own[("init", "", key)] = ""
            if base and protocol:
                assign = "super.init(peer: %%s, of: %s.self)" % name
            elif base:
                assign = "super.init(owning: %s)"
            else:
                assign = "handle = %s"
            # What makes the object of a peer checks the library itself.
            self.emit_constructor(out, entry, operation, words, assign, not base and not protocol, made)
        self.emit_parts(out, entry)
        self.emit_constants(out, entry, True)
        self.emit_members(out, entry, taken, own, False)
        if out[-1] == "":
            out.pop()
        out.append("}")
        out.append("")
        members[name] = own

    def emit_factory(self, out, root):
        """How an object of the library a call gave becomes an object of Swift, and what makes two
        of them the same."""
        name = root["name"]
        protocol = self.made.get(name)
        lifetime = root["lifetime"]
        derived = [entry for entry in self.d["classes"] if entry["kind"] == "object" and entry is not root and self.root(entry["name"]) is root]
        out.append("extension %s {" % name)
        if protocol:
            out.append("    /// The Swift object for a reference the caller owns. An object of the library that an object")
            out.append("    /// of Swift owns is that object: the same one every time, with all it holds. Any other is given")
            out.append("    /// an object of the class it is of — the nearest one this module has —, which releases the")
            out.append("    /// reference.")
        else:
            out.append("    /// The Swift object for a reference the caller owns, of the class the object of the library is")
            out.append("    /// of — the nearest one this module has. The object releases the reference.")
        out.append("    @_spi(Host) public static func taking(_ handle: OpaquePointer) -> Self {")
        if protocol:
            out.append("        if let peer = %s(handle) {" % protocol["peer"]["object"])
            out.append("            let object = Unmanaged<%s>.fromOpaque(peer).takeUnretainedValue()" % name)
            out.append("            %s(handle)" % lifetime["release"])
            out.append("            guard let same = object as? Self else {")
            out.append("                fatalError(\"%s: the library gave a \\(type(of: object)) where a \\(Self.self) is expected\")" % self.library)
            out.append("            }")
            out.append("            return same")
            out.append("        }")
        out.append("        guard let className = %s(handle) else {" % lifetime["className"])
        out.append("            Runtime.check()")
        out.append("            fatalError(\"%s: a reference to no object\")" % self.library)
        out.append("        }")
        out.append("        let made: %s" % name)
        out.append("        switch String(cString: className) {")
        for entry in derived:
            out.append("        case \"%s\": made = %s(owning: handle)" % (entry["name"], entry["name"]))
        out.append("        default: made = %s(owning: handle)" % name)
        out.append("        }")
        out.append("        guard let object = made as? Self else {")
        out.append("            fatalError(\"%s: the library gave a \\(type(of: made)) where a \\(Self.self) is expected\")" % self.library)
        out.append("        }")
        out.append("        return object")
        out.append("    }")
        if protocol:
            out.append("")
            out.append("    /// The same for a reference the library lends for the time of a call: it stays the library's.")
            out.append("    @_spi(Host) public static func lent(_ reference: OpaquePointer) -> Self {")
            out.append("        guard let peer = %s(reference) else {" % protocol["peer"]["object"])
            out.append("            return taking(Runtime.owned(%s(reference)))" % lifetime["retain"])
            out.append("        }")
            out.append("        let object = Unmanaged<%s>.fromOpaque(peer).takeUnretainedValue()" % name)
            out.append("        guard let same = object as? Self else {")
            out.append("            fatalError(\"%s: the library gave a \\(type(of: object)) where a \\(Self.self) is expected\")" % self.library)
            out.append("        }")
            out.append("        return same")
            out.append("    }")
        out.append("}")
        out.append("")
        out.append("/// Two objects of Swift are equal when they stand for the same object of the library: one the")
        out.append("/// library made may be given out as an object of Swift more than once.")
        out.append("extension %s: Hashable {" % name)
        out.append("    public nonisolated static func == (left: %s, right: %s) -> Bool {" % (name, name))
        out.append("        left.objectIdentity == right.objectIdentity")
        out.append("    }")
        out.append("")
        out.append("    public nonisolated func hash(into hasher: inout Hasher) {")
        out.append("        hasher.combine(objectIdentity)")
        out.append("    }")
        out.append("}")
        out.append("")

    def emit_function(self, out, operation):
        where = operation["name"]
        signature, _ = self.signature(operation, "function", where, "")
        named = self.named("", operation)
        if named and named[2]:
            stop("%s: the rules name it a property in Swift, and a function of the library is a function there" % where)
        returns = operation["returns"]
        arrow = "" if returns["kind"] == "void" else " -> %s" % self.swift_type(returns, where)
        names = {parameter["name"]: escape(parameter["name"]) for parameter in operation["parameters"]}
        out.extend(doc(operation["doc"]))
        out.append("@MainActor")
        out.append("public func %s%s%s {" % (escape(named[0] if named else operation["name"]), signature, arrow))
        out.append("    _ = Runtime.verified")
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
        for imported in self.imports:
            out.append("internal import %s" % imported["module"])
            out.append("public import %s" % imported["library"])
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
        if d["handles"]:
            out.append("// MARK: - Handles")
            out.append("")
            self.emit_handles(out)
        if d["structs"]:
            out.append("// MARK: - Structures")
            out.append("")
        for struct in d["structs"]:
            self.emit_struct(out, struct)
        for imported in self.imports:
            if imported["structs"]:
                out.append("// MARK: - The structures of %s" % imported["library"])
                out.append("")
            for struct in imported["structs"]:
                self.emit_imported_struct(out, struct, imported)
        if d["callbacks"]:
            out.append("// MARK: - Callbacks")
            out.append("")
        for callback in d["callbacks"]:
            self.emit_callback(out, callback)
        members = {}
        for entry in d["classes"]:
            out.append("// MARK: - %s" % entry["name"])
            out.append("")
            if entry["kind"] == "value" and entry.get("record"):
                self.emit_record(out, entry)
            elif entry["kind"] == "value":
                self.emit_value(out, entry)
            elif entry["kind"] == "part":
                self.emit_part(out, entry)
            elif entry["kind"] == "borrowed":
                self.emit_borrowed(out, entry)
            else:
                self.emit_object(out, entry, members)
                if not entry["base"]:
                    self.emit_factory(out, entry)
                if entry["name"] in self.made:
                    self.emit_table(out, self.made[entry["name"]])
        for namespace in d["namespaces"]:
            out.append("// MARK: - %s" % namespace["name"])
            out.append("")
            self.emit_namespace(out, namespace)
        if d["functions"] or d["constants"]:
            out.append("// MARK: - Functions")
            out.append("")
        self.emit_constants(out, d, False, "")
        for operation in d["functions"]:
            self.emit_function(out, operation)
        while out and out[-1] == "":
            out.pop()
        return "\n".join(out) + "\n"

    def runtime(self):
        """The runtime of the generated source under the names of this library."""
        functions = self.d["runtime"]["functions"]
        words = {
            "MODULE": self.abi["module"],
            "LIBRARY": self.library,
            "STRING": self.d["runtime"]["string"]["cName"],
            "ERROR": self.d["runtime"]["error"]["cName"],
            "ABI_VERSION": functions["abiVersion"]["cName"],
            "API_SIGNATURE": functions["apiSignature"]["cName"],
            "ERROR_TAKE": functions["errorTake"]["cName"],
            "STRING_CREATE": functions["stringCreate"]["cName"],
            "STRING_RELEASE": functions["stringRelease"]["cName"],
            "LIST_RELEASE": functions["listRelease"]["cName"],
        }
        with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "Runtime.swift.in"), encoding="utf-8") as file:
            written = file.read()
        for word, value in words.items():
            written = written.replace("@%s@" % word, value)
        return written


def main():
    parser = argparse.ArgumentParser(description="Writes the Swift module of a library from the description of its API.")
    parser.add_argument("--description", required=True, help="the description of the API (.api.json)")
    parser.add_argument("--output", required=True, help="the Swift source to write")
    parser.add_argument("--runtime", help="the runtime of the generated source to write (Runtime.swift)")
    arguments = parser.parse_args()

    with open(arguments.description, encoding="utf-8") as file:
        generator = Generator(json.load(file))
    written = [(arguments.output, generator.source())]
    if arguments.runtime:
        written.append((arguments.runtime, generator.runtime()))
    for path, text in written:
        os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
        with open(path, "w", encoding="utf-8", newline="\n") as file:
            file.write(text)


if __name__ == "__main__":
    main()
