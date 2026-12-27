#!/usr/bin/env python3
"""Writes the Rust source of a library from the description of its API.

    generate.py --description PandaUI.api.json --output <crate>/src/generated.rs [--runtime <crate>/src/runtime.rs]

The output is one Rust module: a structure per class of objects, per plain structure, per value,
per handle, per part of an object and per object the library lends, an enum per enum and per
namespace of functions, a function per function — each a call of the C ABI, which the module
declares for itself (`sys`): Rust reads no C header. The runtime
the generated code stands on is written next to it from runtime.rs.in, under the names of the
library, so the crates of two libraries are linked into one program. Both are modules of a crate
whose other sources are written by hand (crate/): its root and the conveniences only Rust has.

Reads the description only (bindings/api/extract.py writes it): no header of the library, no
Clang. What is Rust's own is decided here (README.md of this folder): the names, a reference to a
view as a value that is cloned and dropped, a class as a structure that dereferences to its base,
a callback as a closure. Only the Python standard library is needed.
"""

import argparse
import json
import os
import sys

SUPPORTED_FORMAT = 5

# The type a number of the C ABI has in Rust, by its kind.
NUMBERS = {
    "bool": "bool",
    "int8": "i8",
    "uint8": "u8",
    "int16": "i16",
    "uint16": "u16",
    "int32": "i32",
    "uint32": "u32",
    "int64": "i64",
    "uint64": "u64",
    "usize": "usize",
    "float32": "f32",
    "float64": "f64",
}

# The type a type of C has in a declaration of the C ABI, by its name there.
C_TYPES = {
    "void": "c_void",
    "bool": "bool",
    "char": "c_char",
    "float": "f32",
    "double": "f64",
    "int8_t": "i8",
    "uint8_t": "u8",
    "int16_t": "i16",
    "uint16_t": "u16",
    "int32_t": "i32",
    "uint32_t": "u32",
    "int64_t": "i64",
    "uint64_t": "u64",
    "size_t": "usize",
}

KEYWORDS = {
    "as", "break", "const", "continue", "crate", "else", "enum", "extern", "false", "fn", "for", "if", "impl", "in",
    "let", "loop", "match", "mod", "move", "mut", "pub", "ref", "return", "self", "Self", "static", "struct", "super",
    "trait", "true", "type", "unsafe", "use", "where", "while", "async", "await", "dyn", "abstract", "become", "box",
    "do", "final", "gen", "macro", "override", "priv", "try", "typeof", "unsized", "virtual", "yield",
}


def stop(message):
    sys.exit("bindings/rust/generate.py: " + message)


def ident(name):
    """A name of the library as Rust takes it: one that is a word of the language gets an underscore."""
    return name + "_" if name in KEYWORDS else name


def snake(name):
    """setAccessibilityIdentifier -> set_accessibility_identifier, ResizeEW -> resize_ew, IBeam -> i_beam,
    Physics3DAPI -> physics3d_api, readPixelsRGBA8 -> read_pixels_rgba8: the words of a name as
    the C ABI writes them (bindings/api/extract.py), so a parameter is named here as it is there."""
    out = []
    for index, char in enumerate(name):
        if char.isupper():
            before = name[index - 1] if index else ""
            after = name[index + 1] if index + 1 < len(name) else ""
            dimension = index > 1 and before.isupper() and name[index - 2].isdigit()
            digit = before.isdigit() and after.islower()
            if index and (before.islower() or digit or dimension or (before.isupper() and after.islower())):
                out.append("_")
            out.append(char.lower())
        else:
            out.append(char)
    return "".join(out)


def shouted(name):
    """IBeam -> I_BEAM, PrimaryActionTriggered -> PRIMARY_ACTION_TRIGGERED, LEFT_SHIFT stays: a
    constant in Rust."""
    return name if name == name.upper() else snake(name).upper()


def upper_camel(name):
    """LEFT_SHIFT -> LeftShift, KEY_0 -> Key0, SPACE -> Space, IBeam stays: a case of an enum in
    Rust."""
    if name == name.upper():
        made = "".join(word[:1].upper() + word[1:].lower() for word in name.split("_") if word)
    else:
        made = name[:1].upper() + name[1:]
    if not made or made[0].isdigit():
        made = "_" + made
    return ident(made)


def doc(text, indent=""):
    return ["%s/// %s" % (indent, line) if line else "%s///" % indent for line in text.split("\n")] if text else []


def number(value, kind):
    """A number of the description as a literal of Rust."""
    if kind in ("float32", "float64"):
        written = repr(float(value))
        return written if "." in written or "e" in written or "n" in written else written + ".0"
    return str(int(value))


class Passed:
    """How one argument reaches a function of the C ABI: the statements before the call, what is
    written in the call, the statements right after it and the ones after its check."""

    def __init__(self):
        self.before, self.arguments, self.after, self.written = [], [], [], []


class Crossing:
    """How a function the library calls — a callback, a method of a table — reaches the code of
    Rust: the statements that make its arguments of what the C ABI gave, the arguments of the
    call, the statements after it, the result in the form of C (None — the function returns
    nothing), what is answered when there is nothing to call or the code panicked, and the
    statement that leaves with that answer."""

    def __init__(self):
        self.prepare, self.arguments, self.finish = [], [], []
        self.made, self.fallback, self.leave = None, "", "return;"

    def run(self, called):
        """The statements that make the call `called` and answer the library."""
        if not self.made and not self.finish:
            return ["%s;" % called]
        lines = ["%s%s;" % ("let returned = " if self.made else "", called)]
        lines.extend(self.finish)
        if self.made:
            lines.append(self.made)
        return lines

    def guarded(self, called, indent):
        """The same, kept from a panic: it does not cross into the library."""
        body = self.run(called)
        function = "runtime::answered" if self.made else "runtime::guarded"
        if len(body) == 1 and not self.made:
            return ["%s%s(|| %s);" % (indent, function, body[0][:-1])]
        lines = ["%s%s(%s|| {" % (indent, function, self.fallback + ", " if self.made else "")]
        lines.extend("%s    %s" % (indent, line) for line in body)
        lines.append("%s})%s" % (indent, "" if self.made else ";"))
        return lines


class Generator:
    def __init__(self, described):
        if described.get("format") != SUPPORTED_FORMAT:
            stop("the description has the format %r, this generator reads the format %d" % (described.get("format"), SUPPORTED_FORMAT))
        self.d = described
        self.abi = described["abi"]
        self.library = described["library"]
        self.runtime_names = described["runtime"]
        self.enums = {enum["name"]: enum for enum in described["enums"]}
        self.structs = {struct["name"]: struct for struct in described["structs"]}
        self.handles = {handle["name"]: handle for handle in described["handles"]}
        self.classes = {entry["name"]: entry for entry in described["classes"]}
        self.callbacks = {callback["cName"]: callback for callback in described["callbacks"]}
        # The classes the code of a caller derives from, by the name of the class. A table of
        # methods without a class (the script of a game) is of the sources written by hand.
        self.made = {protocol["class"]: protocol for protocol in described["protocols"] if "class" in protocol}
        self.string = described["runtime"]["string"]["cName"]
        # Every type the C ABI names, by its name there.
        self.sys_names = {self.runtime_names["string"]["cName"], self.runtime_names["error"]["cName"]}
        for group in ("enums", "handles", "structs", "lists", "callbacks", "classes", "protocols"):
            self.sys_names |= {entry["cName"] for entry in described[group]}
        # A type of another library is the one of the crate of that library — the name of the
        # library in small letters — named with the crate: this one may have a type of the same
        # name. Its form in C is declared here again, and how it crosses the border is written
        # here as functions (what the other crate has for it is its own).
        self.imports = described.get("imports", [])
        self.names, self.bridges = {}, {}
        for imported in self.imports:
            crate = imported["library"].lower()
            for entry in imported["enums"] + imported["structs"]:
                self.names[entry["name"]] = "%s::%s" % (crate, entry["local"])
                self.bridges[entry["name"]] = "%s_%s" % (crate, snake(entry["local"]))
                self.sys_names.add(entry["cName"])
            self.enums.update({enum["name"]: enum for enum in imported["enums"]})
            self.structs.update({struct["name"]: struct for struct in imported["structs"]})
        # The functions of the C ABI the source calls, each with its declaration, in the order
        # they are met.
        self.externs = {}
        numbers = {handle["underlying"] for handle in described["handles"]}
        if len(numbers) > 1:
            stop("the handles of a library are of one number type here, and these are of %s" % ", ".join(sorted(numbers)))
        self.handle_number = NUMBERS[numbers.pop()] if numbers else None

    # ---------------------------------------------------------------- what the description says

    def root(self, name):
        entry = self.classes[name]
        while entry["base"]:
            entry = self.classes[entry["base"]]
        return entry

    def ancestors(self, name):
        """The base classes of a class, the nearest first."""
        result, entry = [], self.classes[name]
        while entry["base"]:
            entry = self.classes[entry["base"]]
            result.append(entry)
        return result

    def descendants(self, name):
        return [entry for entry in self.d["classes"] if any(ancestor["name"] == name for ancestor in self.ancestors(entry["name"]))]

    def is_record(self, name):
        """A value whose fields are all of it: a structure of Rust, converted at the border."""
        entry = self.classes[name]
        return entry["kind"] == "value" and bool(entry.get("record"))

    def holder(self, entry):
        """The class whose reference stands for a part in the C ABI: the object it is a part of."""
        while entry["kind"] == "part":
            entry = self.classes[entry["owner"]]
        return entry

    def keeps_closures(self, name, seen=None):
        """Whether a value holds a closure, in a field or in a value of a field: such a
        structure is not printed."""
        seen = seen or set()
        if name in seen:
            return False
        seen.add(name)
        for field in self.classes[name].get("fields") or []:
            described = field["type"]
            described = described["of"] if described["kind"] == "list" else described
            if described["kind"] == "callback":
                return True
            if described["kind"] == "value" and self.keeps_closures(described["class"], seen):
                return True
        return False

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

    # ---------------------------------------------------------------- the C ABI as Rust declares it

    def sys_type(self, text, where, prefix="sys::"):
        """The type of a declaration of the C ABI (`const PUView *`) as Rust writes it."""
        words = [word for word in text.replace("*", " * ").split() if word != "struct"]
        constant = bool(words) and words[0] == "const"
        words = words[1:] if constant else words
        if not words or words[0] in ("*", "const"):
            stop("%s: the C type '%s' has no form in Rust here" % (where, text))
        base, words = words[0], words[1:]
        if base in C_TYPES:
            name = C_TYPES[base]
        elif base in self.sys_names:
            name = prefix + base
        else:
            stop("%s: the C type '%s' is not one the description names" % (where, text))
        if not words:
            return "()" if base == "void" else name
        # Each `*` is a pointer to what is written before it, const or not as that says.
        while words:
            if words[0] == "const":
                constant, words = True, words[1:]
                continue
            if words[0] != "*":
                stop("%s: the C type '%s' has no form in Rust here" % (where, text))
            name = "%s %s" % ("*const" if constant else "*mut", name)
            constant, words = False, words[1:]
        return name

    def sys_field(self, described, where):
        """The type a field of a structure of the C ABI has, by what the description says of it."""
        kind = described["kind"]
        if kind in NUMBERS:
            return NUMBERS[kind]
        if kind == "array":
            return "[%s; %d]" % (NUMBERS[described["of"]["kind"]], described["count"])
        if kind == "enum":
            return self.enums[described["name"]]["cName"]
        if kind == "struct":
            return self.structs[described["name"]]["cName"]
        if kind == "handle":
            return self.handles[described["name"]]["cName"]
        if kind == "token":
            return "*mut c_void"
        if kind == "string":
            return self.string
        if kind in ("object", "value"):
            return "*mut %s" % self.classes[described["class"]]["cName"]
        stop("%s: a field of the kind '%s' has no form in Rust here" % (where, kind))

    def declare(self, c_name, parameters, returns):
        """Notes a function of the C ABI the source calls; `parameters` are (name, type) pairs and
        the types are written as the module `sys` writes them."""
        written = ", ".join("%s: %s" % (ident(name), type_text) for name, type_text in parameters)
        declaration = "pub fn %s(%s)%s;" % (c_name, written, "" if returns == "()" else " -> " + returns)
        known = self.externs.setdefault(c_name, declaration)
        if known != declaration:
            stop("%s is declared twice, differently: '%s' and '%s'" % (c_name, known, declaration))

    def declare_described(self, c_name, c, where):
        """Notes a function the description gives the C signature of."""
        self.declare(
            c_name,
            [(parameter["name"], self.sys_type(parameter["type"], where, "")) for parameter in c["parameters"]],
            self.sys_type(c["returns"], where, ""),
        )

    # ---------------------------------------------------------------- types

    def name(self, name):
        """The name a type has in the sources of this crate: its own, or the path of a type of
        another crate."""
        return self.names.get(name, name)

    @staticmethod
    def present(described):
        """The type of a value that may be absent, when it is there."""
        return {key: value for key, value in described.items() if key != "optional"}

    def sys_value(self, described, where):
        """The type a plain value has in the C ABI, as the sources outside of `sys` name it."""
        kind = described["kind"]
        if kind in NUMBERS:
            return NUMBERS[kind]
        if kind == "enum":
            return "sys::%s" % self.enums[described["name"]]["cName"]
        if kind == "struct":
            return "sys::%s" % self.structs[described["name"]]["cName"]
        if kind == "handle":
            return "sys::%s" % self.handles[described["name"]]["cName"]
        stop("%s: a value of the kind '%s' that may be absent has no form in Rust here" % (where, kind))

    def rust_type(self, described, where, position):
        """The type of a value in the public API: of a parameter ("parameter"), of what a call
        returns or a structure holds ("return")."""
        kind = described["kind"]
        taken = position == "parameter"
        if described.get("optional"):
            return "Option<%s>" % self.rust_type(self.present(described), where, position)
        if kind == "void":
            return "()"
        if kind in NUMBERS:
            return NUMBERS[kind]
        if kind == "array":
            # The numbers of a plain structure, in it: the same array in Rust and in C.
            return "[%s; %d]" % (NUMBERS[described["of"]["kind"]], described["count"])
        if kind == "string":
            return "&str" if taken else "String"
        if kind == "token":
            return "*mut c_void"
        if kind in ("enum", "struct", "handle"):
            return self.name(described["name"])
        if kind == "list":
            return ("&[%s]" if taken else "Vec<%s>") % self.rust_type(described["of"], where, position)
        if kind in ("object", "value"):
            name = described["class"]
            if taken:
                return "Option<&%s>" % name if described.get("nullable") else "&%s" % name
            return "Option<%s>" % name if described.get("nullable") else name
        if kind == "borrowed":
            return "Option<%s>" % described["class"] if described.get("nullable") else described["class"]
        if kind == "part":
            return "&%s<'_>" % described["class"]
        if kind == "callback":
            # What a value holds: a closure another copy of the value holds too.
            return "Option<std::rc::Rc<dyn %s>>" % self.closure_type(self.callbacks[described["name"]], where)
        stop("%s: a value of the kind '%s' has no form in Rust here" % (where, kind))

    def closure_type(self, callback, where):
        """`Fn(&Control)`, `Fn(i32) -> String`: what a closure of the callback is."""
        parameters = [self.called_type(parameter, where) for parameter in callback["parameters"]]
        returns = callback["returns"]
        arrow = "" if returns["kind"] == "void" else " -> %s" % self.rust_type(returns, where, "return")
        # A closure the library calls on a worker thread crosses to it.
        crosses = " + Send" if callback.get("thread") == "worker" else ""
        return "%s(%s)%s%s" % ("Fn" if callback["lifetime"] == "retained" else "FnMut", ", ".join(parameters), arrow, crosses)

    @staticmethod
    def optional(parameter):
        """Whether a callback may be left out: the library says so by its default value."""
        return (parameter.get("default") or {}).get("kind") == "empty"

    def to_sys(self, described, name, where):
        """The expression that passes a value of Rust that is plain in C — a number, an enum, a
        handle, a token, a structure — or one behind a reference."""
        kind = described["kind"]
        if kind in NUMBERS or kind in ("token", "array"):
            return name
        if kind == "enum":
            enum = self.enums[described["name"]]
            return "%s.0" % name if enum["flags"] or enum["open"] else "%s as %s" % (name, NUMBERS[enum["underlying"]])
        if kind == "struct" and described["name"] in self.bridges:
            return "%s_to_sys(%s)" % (self.bridges[described["name"]], name)
        if kind == "struct":
            return "%s.to_sys()" % name
        if kind == "handle":
            return "%s.0" % name
        if kind in ("object", "value", "borrowed") and described.get("nullable"):
            return "%s.map_or(core::ptr::null_mut(), |object| object.as_sys())" % name
        if kind in ("object", "value", "borrowed", "part"):
            return "%s.as_sys()" % name
        stop("%s: a parameter of the kind '%s' has no form in Rust here" % (where, kind))

    def from_sys(self, described, expression, where):
        """The expression that makes a value of Rust of what the C ABI gave by value (a field, an
        argument, an item)."""
        kind = described["kind"]
        if kind in NUMBERS or kind in ("token", "array"):
            return expression
        if kind == "enum":
            enum = self.enums[described["name"]]
            if enum["flags"] or enum["open"]:
                return "%s(%s)" % (self.name(enum["name"]), expression)
            if enum["name"] in self.bridges:
                return "%s_from_sys(%s)" % (self.bridges[enum["name"]], expression)
            return "%s::from_sys(%s)" % (enum["name"], expression)
        if kind == "struct" and described["name"] in self.bridges:
            return "%s_from_sys(%s)" % (self.bridges[described["name"]], expression)
        if kind == "struct":
            return "%s::from_sys(%s)" % (described["name"], expression)
        if kind == "handle":
            return "%s(%s)" % (described["name"], expression)
        stop("%s: a value of the kind '%s' has no form in Rust here" % (where, kind))

    def taken(self, described, reference, where, unsafe=True):
        """The expression that makes the value of Rust of a reference of the C ABI the caller
        owns (`reference` is a NonNull); `unsafe` — it is not written inside an unsafe block."""
        kind = described["kind"]
        if kind in ("object", "value"):
            made = "%s::from_owned(%s)" % (described["class"], reference)
        elif kind == "borrowed":
            made = "%s::from_lent(%s)" % (described["class"], reference)
        else:
            stop("%s: a value of the kind '%s' is not held by a reference" % (where, kind))
        return "unsafe { %s }" % made if unsafe else made

    def same_layout(self, item):
        """Whether an item of a list has in Rust the layout it has in C: the items are passed
        where they are."""
        kind = item["kind"]
        return kind in NUMBERS or kind in ("token", "enum", "handle")

    def default(self, parameter, where):
        """The value the library gives a parameter that is left out, as Rust writes it: Rust has
        no default arguments, so the documentation of the function says it. None — the library
        gives none, or one this generator cannot write."""
        default, described = parameter.get("default"), parameter["type"]
        kind = described["kind"]
        if not default or default["kind"] == "expression" or parameter.get("access") == "inout":
            return None
        if default["kind"] == "bool":
            return "true" if default["value"] else "false"
        if default["kind"] == "number":
            return number(default["value"], kind)
        if default["kind"] == "case":
            enum = self.enums[described["name"]]
            return "%s::%s" % (self.name(enum["name"]), self.case_name(enum, default["name"]))
        if default["kind"] == "empty":
            if kind == "callback":
                return "None" if self.callbacks[described["name"]]["lifetime"] == "retained" else None
            if kind == "string":
                return "\"\""
            if kind == "list":
                return "&[]"
            if kind == "token":
                return "core::ptr::null_mut()"
            if described.get("nullable") or described.get("optional"):
                return "None"
            if kind in ("struct", "handle"):
                return "%s::default()" % self.name(described["name"])
            if kind == "value":
                return "&%s::new()" % described["class"]
            return None
        stop("%s: a default value of the kind '%s' is not known to this generator" % (where, default["kind"]))

    # ---------------------------------------------------------------- names

    @staticmethod
    def case_name(enum, name):
        """A case of an enum: a variant of a Rust enum, a constant of a set of flags."""
        return ident(shouted(name)) if enum["flags"] or enum["open"] else upper_camel(name)

    @staticmethod
    def local_name(c_name, prefix, where):
        """`pandaui_view_set_hidden` of `pandaui_view` -> `set_hidden`: a function is named in
        Rust as the C ABI names it, without the words of what it belongs to. Two methods C++
        tells apart by their arguments have two names there already."""
        if not c_name.startswith(prefix + "_") or len(c_name) <= len(prefix) + 1:
            stop("%s: the C name '%s' does not begin with '%s_'" % (where, c_name, prefix))
        return ident(c_name[len(prefix) + 1 :])

    def constructor_name(self, entry, operation):
        """`create` -> `new`, `create_with_text` -> `with_text`."""
        name = self.local_name(operation["cName"], entry["cPrefix"], entry["name"])
        if name == "create":
            return "new"
        if not name.startswith("create_"):
            stop("%s: the constructor '%s' is not named as this generator expects" % (entry["name"], operation["cName"]))
        return ident(name[len("create_") :])

    def getter_name(self, entry, found):
        """`get_text` -> `text`, `is_hidden` stays: a property is read by its name."""
        name = self.local_name(found["getter"]["cName"], entry["cPrefix"], entry["name"])
        return ident(name[len("get_") :]) if name.startswith("get_") and len(name) > 4 else name

    # ---------------------------------------------------------------- a call

    def parameter_list(self, operation, where):
        """(name, type, whether the function changes it) of every parameter of a function of the
        public API."""
        found = []
        for parameter in operation["parameters"]:
            described = parameter["type"]
            name = ident(snake(parameter["name"]))
            if described["kind"] == "callback":
                callback = self.callbacks[described["name"]]
                closure = self.closure_type(callback, where)
                if callback["lifetime"] == "scoped":
                    found.append((name, "impl %s" % closure, True))
                elif self.optional(parameter):
                    found.append((name, "Option<Box<dyn %s>>" % closure, False))
                else:
                    found.append((name, "impl %s + 'static" % closure, False))
            elif parameter.get("access") == "inout":
                found.append((name, "&mut %s" % self.rust_type(described, where, "return"), False))
            else:
                found.append((name, self.rust_type(described, where, "parameter"), False))
        return found

    def parameters(self, operation, where, receiver=None):
        """`&self, view: &View, index: usize`: the parameters of a function of the public API."""
        parts = [receiver] if receiver else []
        parts.extend("%s%s: %s" % ("mut " if changed else "", name, type_text) for name, type_text, changed in self.parameter_list(operation, where))
        return ", ".join(parts)

    def defaults(self, operation, where):
        """The lines of the documentation that say what the library gives the parameters it lets
        a caller of C++ leave out."""
        found = []
        for parameter in operation["parameters"]:
            default = self.default(parameter, where)
            if default:
                found.append("`%s`: `%s`" % (ident(snake(parameter["name"])), default))
        if not found:
            return []
        return ["", "What the library gives an argument left out in C++ — %s." % ", ".join(found)]

    def passed(self, parameter, name, where):
        """How the value `name` of a parameter is passed to a function of the C ABI."""
        described, result = parameter["type"], Passed()
        kind = described["kind"]
        record = kind == "value" and self.is_record(described["class"])
        if described.get("optional"):
            # In the C ABI the address of the value, or no address: there for the time of the call.
            if parameter.get("access") == "inout":
                stop("%s: a place of a value that may be absent has no form in Rust here" % where)
            present, plain = self.present(described), name.replace(".", "_")
            result.before = ["let %s_sys: Option<%s> = %s.map(|value| %s);" % (
                plain, self.sys_value(present, where), name, self.to_sys(present, "value", where))]
            result.arguments = ["%s_sys.as_ref().map_or(core::ptr::null(), |value| value as *const _)" % plain]
            return result
        if parameter.get("access") == "inout":
            if record:
                # The value of the caller in the form of C for the time of the call, read back
                # after it.
                result.before = ["let %s_sys = %s.bridged();" % (name, name)]
                result.arguments = ["%s_sys.handle" % name]
                result.written = ["*%s = unsafe { %s::read(%s_sys.handle) };" % (name, described["class"], name)]
            elif kind == "value":
                result.arguments = ["%s.as_sys()" % name]  # changed where it is
            else:
                place = "*%s" % name if kind in NUMBERS or kind == "token" else "(*%s)" % name
                result.before = ["let mut %s_sys = %s;" % (name, self.to_sys(described, place, where))]
                result.arguments = ["&mut %s_sys" % name]
                result.written = ["*%s = %s;" % (name, self.from_sys(described, "%s_sys" % name, where))]
        elif kind == "string":
            result.arguments = ["%s.as_ptr() as *const c_char" % name, "%s.len()" % name]
        elif kind == "callback":
            callback = self.callbacks[described["name"]]
            if callback["lifetime"] == "scoped":
                result.before = ["let mut %s_scope = %s { body: &mut %s, panic: None };" % (name, self.scope(callback), name)]
                result.arguments = ["%s_scope.callback()" % name]
                # A panic of the closure goes on once the library has returned.
                result.after = ["%s_scope.finish();" % name]
            elif parameter.get("held"):
                # A closure a value holds: the library is given one that calls it.
                plain = name.replace(".", "_")
                result.before = [
                    "let %s_sys = match %s.clone() {" % (plain, name),
                    "    Some(body) => %s(%s)," % (self.keeper(callback), self.forwarding(callback)),
                    "    None => %s," % self.nothing(callback),
                    "};",
                ]
                result.arguments = ["%s_sys" % plain]
            elif self.optional(parameter):
                result.before = [
                    "let %s_sys = match %s {" % (name, name),
                    "    Some(body) => %s(body)," % self.keeper(callback),
                    "    None => %s," % self.nothing(callback),
                    "};",
                ]
                result.arguments = ["%s_sys" % name]
            else:
                result.before = ["let %s_sys = %s(Box::new(%s));" % (name, self.keeper(callback), name)]
                result.arguments = ["%s_sys" % name]
        elif record:
            plain = name.replace(".", "_")
            if described.get("nullable"):
                result.before = ["let %s_sys = %s.as_ref().map(|value| value.bridged());" % (plain, name)]
                result.arguments = ["%s_sys.as_ref().map_or(core::ptr::null(), |value| value.handle as *const _)" % plain]
            else:
                result.before = ["let %s_sys = %s.bridged();" % (plain, name)]
                result.arguments = ["%s_sys.handle" % plain]
        elif kind == "list":
            item, plain = described["of"], name.replace(".", "_")
            if self.same_layout(item):
                # The items where the caller has them: they are in Rust what they are in C.
                result.arguments = ["%s.as_ptr() as *const %s" % (name, self.plain_item(item)), "%s.len()" % name]
                return result
            if item["kind"] == "string":
                made = "sys::%s { bytes: item.as_ptr() as *const c_char, length: item.len() }" % self.string
                result.before = ["let %s_sys: Vec<sys::%s> = %s.iter().map(|item| %s).collect();" % (plain, self.string, name, made)]
            elif item["kind"] == "value" and self.is_record(item["class"]):
                c_name = self.classes[item["class"]]["cName"]
                result.before = [
                    "let %s_kept: Vec<_> = %s.iter().map(|item| item.bridged()).collect();" % (plain, name),
                    "let %s_sys: Vec<*const sys::%s> = %s_kept.iter().map(|item| item.handle as *const _).collect();" % (plain, c_name, plain),
                ]
            elif item["kind"] in ("object", "value"):
                c_name = self.classes[item["class"]]["cName"]
                pointer = "*mut" if item["kind"] == "object" else "*const"
                result.before = ["let %s_sys: Vec<%s sys::%s> = %s.iter().map(|item| item.as_sys() as %s _).collect();" % (plain, pointer, c_name, name, pointer)]
            else:
                result.before = ["let %s_sys: Vec<_> = %s.iter().copied().map(|item| %s).collect();" % (plain, name, self.to_sys(item, "item", where))]
            result.arguments = ["%s_sys.as_ptr()" % plain, "%s_sys.len()" % plain]
        else:
            result.arguments = [self.to_sys(described, name, where)]
        return result

    def plain_item(self, item):
        """The type an item of a list has in the C ABI, where it is in Rust what it is in C."""
        kind = item["kind"]
        if kind == "token":
            return "*mut c_void"
        if kind == "enum":
            return NUMBERS[self.enums[item["name"]]["underlying"]]
        if kind == "handle":
            return NUMBERS[self.handles[item["name"]]["underlying"]]
        return NUMBERS[kind]

    def forwarding(self, callback):
        """`Box::new(move |a, b| body(a, b))`: the closure the library keeps for one a value holds."""
        names = ", ".join("argument%d" % index for index, _ in enumerate(callback["parameters"]))
        return "Box::new(move |%s| body(%s))" % (names, names)

    def call(self, operation, receiver, where, names=None):
        """The lines of the body of a function that makes one call of the C ABI and returns its
        result. `receiver` is how the object of the call is passed (a Passed, or None), `names`
        what each parameter is called here when it is not its own name."""
        self.declare_described(operation["cName"], operation["c"], where)
        lines, arguments, after, written = [], [], [], []
        passed = [receiver] if receiver else []
        for parameter in operation["parameters"]:
            name = (names or {}).get(parameter["name"]) or ident(snake(parameter["name"]))
            passed.append(self.passed(parameter, name, where))
        for one in passed:
            lines.extend(one.before)
            arguments.extend(one.arguments)
            after.extend(one.after)
            written.extend(one.written)
        returns = operation["returns"]
        kind = returns["kind"]
        if returns.get("optional"):
            # The call says whether there is a value, and writes it into the place it is given.
            present = self.present(returns)
            lines.append("let mut returned_sys: %s = unsafe { core::mem::zeroed() };" % self.sys_value(present, where))
            lines.append("let returned = unsafe { sys::%s(%s) };" % (operation["cName"], ", ".join(arguments + ["&mut returned_sys"])))
            lines.extend(after)
            lines.append("runtime::check();")
            lines.extend(written)
            lines.append("if returned { Some(%s) } else { None }" % self.from_sys(present, "returned_sys", where))
            return lines
        expression = "unsafe { sys::%s(%s) }" % (operation["cName"], ", ".join(arguments))
        if kind == "void":
            lines.append("%s;" % expression)
            lines.extend(after)
            lines.append("runtime::check();")
            lines.extend(written)
            return lines
        lines.append("let returned = %s;" % expression)
        lines.extend(after)
        if kind == "string":
            lines.append("let returned = runtime::text(returned);")
            lines.extend(written)
            lines.append("returned")
        elif kind in ("object", "value", "borrowed") and not returns.get("nullable"):
            lines.append("let returned = runtime::owned(returned);")
            lines.extend(written)
            lines.append(self.taken(returns, "returned", where))
        elif kind in ("object", "value", "borrowed"):
            lines.append("runtime::check();")
            lines.extend(written)
            lines.append("NonNull::new(returned).map(|object| %s)" % self.taken(returns, "object", where))
        elif kind == "list":
            item = returns["of"]
            lines.append("runtime::check();")
            lines.extend(written)
            if item["kind"] == "string":
                lines.append("unsafe { runtime::texts(returned.items, returned.count) }")
            elif item["kind"] in ("object", "value"):
                lines.append("unsafe { runtime::list(returned.items, returned.count, |item| %s) }" % self.taken(item, "runtime::owned(item)", where, False))
            else:
                lines.append("unsafe { runtime::list(returned.items, returned.count, |item| %s) }" % self.from_sys(item, "item", where))
        else:
            lines.append("runtime::check();")
            lines.extend(written)
            lines.append(self.from_sys(returns, "returned", where))
        return lines

    def receiver(self, entry, operation):
        """(`&self` or `&mut self`, how the object of the call is passed) for an operation of a
        class or of a structure; (None, None) for one that is called on nothing."""
        if operation.get("static") or operation in entry.get("constructors", []):
            return None, None
        kind, name, passed = entry["kind"], entry["name"], Passed()
        changes = kind in ("struct", "value") and not operation["const"]
        if kind == "struct" and not changes:
            passed.arguments = ["self.to_sys()"]
        elif kind == "struct":
            passed.before = ["let mut self_sys = self.to_sys();"]
            passed.arguments = ["&mut self_sys"]
            passed.written = ["*self = %s::from_sys(self_sys);" % name]
        elif kind == "value" and entry.get("record"):
            passed.before = ["let self_sys = self.bridged();"]
            passed.arguments = ["self_sys.handle"]
            if changes:
                passed.written = ["*self = unsafe { %s::read(self_sys.handle) };" % name]
        else:
            passed.arguments = ["self.as_sys()"]
        return ("&mut self" if changes else "&self"), passed

    def function(self, out, indent, operation, name, entry, where, verify):
        """A function of the public API over one function of the C ABI: of `entry` (a class or a
        structure), or of nothing."""
        written, receiver = self.receiver(entry, operation) if entry else (None, None)
        returns = self.rust_type(operation["returns"], where, "return")
        out.extend(doc(operation["doc"], indent))
        out.extend(indent + ("/// " + line if line else "///") for line in self.defaults(operation, where) if operation["doc"] or line)
        if operation.get("thread") == "any":
            # Every function belongs to the main thread unless its description says otherwise.
            out.extend([indent + "///"] if operation["doc"] else [])
            out.append(indent + "/// May be called on any thread.")
        out.append("%s#[track_caller]" % indent)
        out.append("%spub fn %s(%s)%s {" % (indent, name, self.parameters(operation, where, written), "" if returns == "()" else " -> " + returns))
        if verify or not receiver:
            out.append("%s    runtime::verified();" % indent)
        out.extend("%s    %s" % (indent, line) for line in self.call(operation, receiver, where))
        out.append("%s}" % indent)

    def clearing(self, out, indent, operation, setter, entry, where, verify, taken):
        """`clear_on_click` next to `set_on_click`: a setter takes a closure, and a closure cannot
        be none, so what takes the closure back is a function of its own. The C ABI says it by
        a callback without a function."""
        parameters = operation["parameters"]
        if not setter.startswith("set_") or len(parameters) != 1 or operation["returns"]["kind"] != "void":
            return
        described = parameters[0]["type"]
        if described["kind"] != "callback" or self.optional(parameters[0]):
            return
        callback = self.callbacks[described["name"]]
        name = "clear_" + setter[len("set_"):]
        if callback["lifetime"] != "retained" or name in taken:
            return
        taken.add(name)
        written, receiver = self.receiver(entry, operation) if entry else (None, None)
        passed = receiver or Passed()
        out.append("")
        out.append("%s/// Takes back the closure `%s` was given: nothing is called any more." % (indent, setter))
        out.append("%s#[track_caller]" % indent)
        out.append("%spub fn %s(%s) {" % (indent, name, written or ""))
        if verify or not receiver:
            out.append("%s    runtime::verified();" % indent)
        lines = list(passed.before)
        lines.append("unsafe { sys::%s(%s) };" % (operation["cName"], ", ".join(list(passed.arguments) + [self.nothing(callback)])))
        lines.extend(passed.after)
        lines.append("runtime::check();")
        lines.extend(passed.written)
        out.extend("%s    %s" % (indent, line) for line in lines)
        out.append("%s}" % indent)

    def constant(self, out, indent, constant, name, where):
        """A constant of the library: a function that reads it there."""
        read = dict(constant, parameters=[], returns=constant["type"], static=True)
        self.function(out, indent, read, name, None, where, True)

    @staticmethod
    def keeper(callback):
        return "kept_" + snake(callback["cName"])

    @staticmethod
    def nothing(callback):
        return "sys::%s { context: core::ptr::null_mut(), invoke: None, release: None }" % callback["cName"]

    @staticmethod
    def scope(callback):
        return callback["cName"] + "Scope"

    # ---------------------------------------------------------------- the parts of the file

    def emit_enum(self, out, enum):
        name, raw = enum["name"], NUMBERS[enum["underlying"]]
        if not enum["cases"]:
            stop("%s: an enum without cases has no form in Rust" % name)
        out.extend(doc(enum["doc"]))
        if enum["flags"] or enum["open"]:
            # A line of its own after what the library says of the type, when it says anything.
            if enum["doc"]:
                out.append("///")
            if enum["flags"]:
                out.append("/// A set: its values are joined with `|`.")
            else:
                out.append("/// Open: a number that is none of these is a value too.")
            out.append("#[derive(Clone, Copy, Debug, Default, PartialEq, Eq, Hash)]")
            out.append("#[repr(transparent)]")
            out.append("pub struct %s(pub %s);" % (name, raw))
            out.append("")
            out.append("impl %s {" % name)
            for case in enum["cases"]:
                out.extend(doc(case["doc"], "    "))
                out.append("    pub const %s: %s = %s(%d);" % (self.case_name(enum, case["name"]), name, name, case["value"]))
            if enum["flags"]:
                out.append("")
                out.append("    /// Whether every value of `other` is in the set.")
                out.append("    pub const fn contains(self, other: %s) -> bool {" % name)
                out.append("        self.0 & other.0 == other.0")
                out.append("    }")
                out.append("")
                out.append("    /// Whether the set has no value.")
                out.append("    pub const fn is_empty(self) -> bool {")
                out.append("        self.0 == 0")
                out.append("    }")
            out.append("}")
            if enum["flags"]:
                for trait, method, operator in (("BitOr", "bitor", "|"), ("BitAnd", "bitand", "&")):
                    out.append("")
                    out.append("impl core::ops::%s for %s {" % (trait, name))
                    out.append("    type Output = %s;" % name)
                    out.append("")
                    out.append("    fn %s(self, other: %s) -> %s {" % (method, name, name))
                    out.append("        %s(self.0 %s other.0)" % (name, operator))
                    out.append("    }")
                    out.append("}")
                    out.append("")
                    out.append("impl core::ops::%sAssign for %s {" % (trait, name))
                    out.append("    fn %s_assign(&mut self, other: %s) {" % (method, name))
                    out.append("        self.0 %s= other.0;" % operator)
                    out.append("    }")
                    out.append("}")
        else:
            out.append("#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]")
            out.append("#[repr(%s)]" % raw)
            out.append("pub enum %s {" % name)
            # Two names of one number: the first is the case, the others are its other names.
            first, others = {}, []
            for case in enum["cases"]:
                if case["value"] in first:
                    others.append(case)
                    continue
                first[case["value"]] = case
                out.extend(doc(case["doc"], "    "))
                out.append("    %s = %d," % (self.case_name(enum, case["name"]), case["value"]))
            out.append("}")
            out.append("")
            out.append("impl %s {" % name)
            for case in others:
                out.extend(doc(case["doc"], "    "))
                out.append("    pub const %s: %s = %s::%s;" % (ident(shouted(case["name"])), name, name, self.case_name(enum, first[case["value"]]["name"])))
            if others:
                out.append("")
            out.append("    pub(crate) fn from_sys(value: %s) -> %s {" % (raw, name))
            out.append("        match value {")
            for value, case in first.items():
                out.append("            %d => %s::%s," % (value, name, self.case_name(enum, case["name"])))
            out.append("            _ => runtime::unknown(\"%s\", value as i64)," % name)
            out.append("        }")
            out.append("    }")
            out.append("}")
        out.append("")

    def emit_struct(self, out, struct):
        name, where = struct["name"], struct["name"]
        # A member is named in the case of Rust (`cellSize` is `cell_size`); the structure of C
        # keeps the name of the library.
        fields = [(ident(snake(field["name"])), self.rust_type(field["type"], where, "return"), field) for field in struct["fields"]]
        taken = {field_name for field_name, _, _ in fields} | {"from_sys", "to_sys", "default"}
        if len(taken) != len(fields) + 3:
            stop("%s: two fields have one name in Rust" % where)
        out.extend(doc(struct["doc"]))
        out.append("#[derive(Clone, Copy, Debug, PartialEq)]")
        out.append("pub struct %s {" % name)
        for field_name, field_type, field in fields:
            out.extend(doc(field["doc"], "    "))
            out.append("    pub %s: %s," % (field_name, field_type))
        out.append("}")
        out.append("")
        out.append("impl %s {" % name)
        # `new` is the first constructor the library declares, and the constructor of the fields
        # for a structure it declares none for. A constructor that takes the fields, in their
        # order, is written here: it is no call.
        memberwise = [(field_name, field_type) for field_name, field_type, _ in fields]
        constructors = []
        for operation in struct.get("constructors", []):
            member = self.constructor_name(struct, operation)
            listed = [(parameter_name, type_text) for parameter_name, type_text, _ in self.parameter_list(operation, where)]
            constructors.append((member, operation, listed == memberwise))
        if not any(member == "new" for member, _, _ in constructors):
            constructors.insert(0, ("new", None, True))
        for member, operation, plain in constructors:
            if member in taken:
                stop("%s: two members of the structure are named '%s' in Rust" % (where, member))
            taken.add(member)
            if plain:
                out.extend(doc(operation["doc"], "    ") if operation else [])
                out.append("    pub const fn %s(%s) -> %s {" % (member, ", ".join("%s: %s" % pair for pair in memberwise), name))
                out.append("        %s { %s }" % (name, ", ".join(field_name for field_name, _ in memberwise)))
                out.append("    }")
            else:
                self.function(out, "    ", dict(operation, returns={"kind": "struct", "name": name}), member, None, "%s.%s" % (where, member), True)
            out.append("")
        # The other names the library gives a field (`r` of a color for `x` of a vector).
        for field_name, field_type, field in fields:
            for alias in field.get("aliases", []):
                alias = ident(snake(alias))
                if alias in taken or "set_" + alias in taken:
                    stop("%s: the other name '%s' of the field '%s' is taken" % (where, alias, field_name))
                taken |= {alias, "set_" + alias}
                out.append("    /// The field `%s` by its other name." % field_name)
                out.append("    pub const fn %s(&self) -> %s {" % (alias, field_type))
                out.append("        self.%s" % field_name)
                out.append("    }")
                out.append("")
                out.append("    pub fn set_%s(&mut self, value: %s) {" % (alias, field_type))
                out.append("        self.%s = value;" % field_name)
                out.append("    }")
                out.append("")
        self.emit_members(out, struct, taken, True)
        if out[-1] != "":
            out.append("")
        out.append("    pub(crate) fn from_sys(value: sys::%s) -> %s {" % (struct["cName"], name))
        out.append("        %s {" % name)
        for field_name, _, field in fields:
            out.append("            %s: %s," % (field_name, self.from_sys(field["type"], "value.%s" % ident(field["name"]), where)))
        out.append("        }")
        out.append("    }")
        out.append("")
        out.append("    pub(crate) fn to_sys(self) -> sys::%s {" % struct["cName"])
        out.append("        sys::%s {" % struct["cName"])
        for field_name, _, field in fields:
            out.append("            %s: %s," % (ident(field["name"]), self.to_sys(field["type"], "self.%s" % field_name, where)))
        out.append("        }")
        out.append("    }")
        out.append("}")
        out.append("")
        self.declare(struct["default"], [], struct["cName"])
        out.append("impl Default for %s {" % name)
        out.append("    /// As the library makes it when nothing is said.")
        out.append("    fn default() -> %s {" % name)
        out.append("        runtime::verified();")
        out.append("        let made = %s::from_sys(unsafe { sys::%s() });" % (name, struct["default"]))
        out.append("        runtime::check();")
        out.append("        made")
        out.append("    }")
        out.append("}")
        out.append("")

    def emit_imported(self, out, imported):
        """What converts the types of another library at the border of the C ABI, for the calls
        of this crate: a function per direction, over the fields and the cases the other crate
        publishes."""
        where = imported["library"]
        for enum in imported["enums"]:
            if enum["flags"] or enum["open"]:
                continue  # a number in a structure of one field: made and read where it is used
            name, raw = self.names[enum["name"]], NUMBERS[enum["underlying"]]
            first = {}
            for case in enum["cases"]:
                first.setdefault(case["value"], case)
            out.append("fn %s_from_sys(value: %s) -> %s {" % (self.bridges[enum["name"]], raw, name))
            out.append("    match value {")
            for value, case in first.items():
                out.append("        %d => %s::%s," % (value, name, self.case_name(enum, case["name"])))
            out.append("        _ => runtime::unknown(\"%s\", value as i64)," % enum["local"])
            out.append("    }")
            out.append("}")
            out.append("")
        for struct in imported["structs"]:
            name, bridge = self.names[struct["name"]], self.bridges[struct["name"]]
            fields = [(ident(snake(field["name"])), field) for field in struct["fields"]]
            out.append("fn %s_from_sys(value: sys::%s) -> %s {" % (bridge, struct["cName"], name))
            out.append("    %s {" % name)
            for field_name, field in fields:
                out.append("        %s: %s," % (field_name, self.from_sys(field["type"], "value.%s" % ident(field["name"]), where)))
            out.append("    }")
            out.append("}")
            out.append("")
            out.append("fn %s_to_sys(value: %s) -> sys::%s {" % (bridge, name, struct["cName"]))
            out.append("    sys::%s {" % struct["cName"])
            for field_name, field in fields:
                out.append("        %s: %s," % (ident(field["name"]), self.to_sys(field["type"], "value.%s" % field_name, where)))
            out.append("    }")
            out.append("}")
            out.append("")

    def emit_handles(self, out):
        """A handle is a structure of its number. What every handle of the library has is a
        trait: code written over the crate — the fields of a script, a table keyed by a handle —
        takes any of them by it."""
        number_type = self.handle_number
        out.append("/// A handle of %s: a number that names a thing the library keeps — the type says which kind" % self.library)
        out.append("/// of thing. The number 0 names nothing.")
        out.append("pub trait Handle: Copy + Default + PartialEq + Eq + core::hash::Hash + core::fmt::Debug + 'static {")
        out.append("    /// The name of the type.")
        out.append("    const NAME: &'static str;")
        out.append("")
        out.append("    /// The number of the handle, to tell handles apart: for a log, for a save file.")
        out.append("    fn id(self) -> %s;" % number_type)
        out.append("")
        out.append("    /// Whether the handle names something.")
        out.append("    fn is_valid(self) -> bool {")
        out.append("        self.id() != 0")
        out.append("    }")
        out.append("")
        out.append("    /// For the sources of the crate: the handle of a number the library gave.")
        out.append("    #[doc(hidden)]")
        out.append("    fn from_id(id: %s) -> Self;" % number_type)
        out.append("")
        out.append("    /// For the sources of the crate: a text constant the library gave the type, by its name")
        out.append("    /// there.")
        out.append("    #[doc(hidden)]")
        out.append("    fn constant(name: &str) -> Option<&'static str>;")
        out.append("}")
        out.append("")
        for handle in self.d["handles"]:
            name = handle["name"]
            out.extend(doc(handle["doc"]))
            out.append("#[derive(Clone, Copy, Debug, Default, PartialEq, Eq, Hash)]")
            out.append("#[repr(transparent)]")
            out.append("pub struct %s(%s);" % (name, number_type))
            out.append("")
            out.append("impl %s {" % name)
            for constant in handle["constants"]:
                out.extend(doc(constant["doc"], "    "))
                out.append("    pub const %s: &'static str = \"%s\";" % (ident(shouted(constant["name"])), constant["value"]))
                out.append("")
            if handle["constructible"]:
                out.append("    pub const fn new(id: %s) -> %s {" % (number_type, name))
                out.append("        %s(id)" % name)
                out.append("    }")
            else:
                out.append("    // A handle of this type is given by the library, not made from a number.")
            out.append("")
            out.append("    /// The number of the handle, to tell handles apart: for a log, for a save file.")
            out.append("    pub const fn id(self) -> %s {" % number_type)
            out.append("        self.0")
            out.append("    }")
            out.append("")
            out.append("    /// Whether the handle names something.")
            out.append("    pub const fn is_valid(self) -> bool {")
            out.append("        self.0 != 0")
            out.append("    }")
            out.append("}")
            out.append("")
            out.append("impl Handle for %s {" % name)
            out.append("    const NAME: &'static str = \"%s\";" % name)
            out.append("")
            out.append("    fn id(self) -> %s {" % number_type)
            out.append("        self.0")
            out.append("    }")
            out.append("")
            out.append("    fn from_id(id: %s) -> %s {" % (number_type, name))
            out.append("        %s(id)" % name)
            out.append("    }")
            out.append("")
            if handle["constants"]:
                out.append("    fn constant(name: &str) -> Option<&'static str> {")
                out.append("        match name {")
                for constant in handle["constants"]:
                    out.append("            \"%s\" => Some(\"%s\")," % (constant["name"], constant["value"]))
                out.append("            _ => None,")
                out.append("        }")
                out.append("    }")
            else:
                out.append("    fn constant(_name: &str) -> Option<&'static str> {")
                out.append("        None")
                out.append("    }")
            out.append("}")
            out.append("")

    def fallback(self, described, where):
        """What a callback answers when there is nothing to call, or when its closure panicked."""
        kind = described["kind"]
        if kind == "void":
            return ""
        if kind == "bool":
            return "false"
        if kind in ("float32", "float64"):
            return "0.0"
        if kind in NUMBERS or kind in ("enum", "handle"):
            return "0"
        if kind == "struct":
            return "unsafe { core::mem::zeroed() }"
        if kind in ("token", "object"):
            return "core::ptr::null_mut()"
        if kind == "string":
            return "sys::%s { bytes: core::ptr::null(), length: 0 }" % self.string
        stop("%s: a callback that returns a value of the kind '%s' has no form in Rust yet" % (where, kind))

    def called_type(self, parameter, where):
        """The type a function the library calls is given an argument by: what the library
        lends for the call is a reference."""
        described = parameter["type"]
        kind = described["kind"]
        if parameter.get("access") == "inout":
            return "&mut %s" % self.rust_type(described, where, "return")
        if kind in ("object", "value") and not described.get("nullable"):
            return "&%s" % described["class"]
        if kind in ("object", "value"):
            return "Option<&%s>" % described["class"]
        if kind == "list":
            return "&[%s]" % self.rust_type(described["of"], where, "return")
        return self.rust_type(described, where, "parameter")

    def crossing(self, parameters, returns, where):
        """How a function the library calls with these parameters reaches Rust (a Crossing)."""
        crossing = Crossing()
        if any(found.get("optional") for found in [returns] + [parameter["type"] for parameter in parameters]):
            stop("%s: a function the library calls with a value that may be absent has no form in Rust yet" % where)
        crossing.fallback = fallback = self.fallback(returns, where)
        crossing.leave = leave = "return %s;" % fallback if fallback else "return;"
        prepare, arguments, finish = crossing.prepare, crossing.arguments, crossing.finish
        for parameter in parameters:
            described, name = parameter["type"], ident(snake(parameter["name"]))
            kind = described["kind"]
            record = kind == "value" and self.is_record(described["class"])
            if parameter.get("access") == "inout":
                prepare.append("if %s.is_null() {" % name)
                prepare.append("    %s" % leave)
                prepare.append("}")
                if record:
                    prepare.append("let mut %s_value = unsafe { %s::read(%s) };" % (name, described["class"], name))
                    finish.append("unsafe { %s_value.write(%s) };" % (name, name))
                elif kind == "value":
                    stop("%s: a function the library calls to change a value kept behind a reference has no form in Rust yet" % where)
                else:
                    prepare.append("let mut %s_value = %s;" % (name, self.from_sys(described, "unsafe { *%s }" % name, where)))
                    finish.append("unsafe { *%s = %s };" % (name, self.to_sys(described, "%s_value" % name, where)))
                arguments.append("&mut %s_value" % name)
            elif kind in ("object", "value") and not record:
                # The reference is lent for the call: the code is given it without owning it.
                made = "core::mem::ManuallyDrop::new(unsafe { %s::from_owned(%%s) })" % described["class"]
                if described.get("nullable"):
                    prepare.append("let %s = NonNull::new(%s as *mut _).map(|object| %s);" % (name, name, made % "object"))
                    arguments.append("%s.as_deref()" % name)
                else:
                    prepare.append("let Some(%s) = NonNull::new(%s as *mut _) else { %s };" % (name, name, leave))
                    prepare.append("let %s = %s;" % (name, made % name))
                    arguments.append("&*%s" % name)
            elif record:
                prepare.append("if %s.is_null() {" % name)
                prepare.append("    %s" % leave)
                prepare.append("}")
                prepare.append("let %s = unsafe { %s::read(%s) };" % (name, described["class"], name))
                arguments.append("&%s" % name)
            elif kind == "borrowed":
                if described.get("nullable"):
                    arguments.append("NonNull::new(%s).map(|object| unsafe { %s::from_lent(object) })" % (name, described["class"]))
                else:
                    prepare.append("let Some(%s) = NonNull::new(%s) else { %s };" % (name, name, leave))
                    arguments.append("unsafe { %s::from_lent(%s) }" % (described["class"], name))
            elif kind == "string":
                prepare.append("let %s = unsafe { runtime::lent_text(%s, %s_length) };" % (name, name, name))
                arguments.append("&%s" % name)
            elif kind == "list":
                item = described["of"]
                open_enum = item["kind"] == "enum" and (self.enums[item["name"]]["flags"] or self.enums[item["name"]]["open"])
                if item["kind"] in NUMBERS or item["kind"] in ("token", "handle") or open_enum:
                    # The items where the library has them: they are in Rust what they are in C.
                    prepare.append("let %s = unsafe { runtime::lent(%s as *const %s, %s_count) };" % (
                        name, name, self.rust_type(item, where, "return"), name))
                    arguments.append(name)
                elif item["kind"] in ("enum", "struct"):
                    prepare.append("let %s: Vec<_> = unsafe { runtime::lent(%s, %s_count) }.iter().copied().map(|item| %s).collect();" % (
                        name, name, name, self.from_sys(item, "item", where)))
                    arguments.append("&%s" % name)
                elif item["kind"] == "string":
                    prepare.append("let %s: Vec<String> = unsafe { runtime::lent(%s, %s_count) }.iter()"
                                   ".map(|item| unsafe { runtime::lent_text(item.bytes, item.length) }.into_owned()).collect();" % (name, name, name))
                    arguments.append("&%s" % name)
                elif item["kind"] == "value" and self.is_record(item["class"]):
                    # Each is read where the library has it: a structure of Rust holds its fields.
                    prepare.append("let %s: Vec<%s> = unsafe { runtime::lent(%s, %s_count) }.iter()"
                                   ".filter(|item| !item.is_null()).map(|item| unsafe { %s::read(*item) }).collect();" % (
                                       name, item["class"], name, name, item["class"]))
                    arguments.append("&%s" % name)
                else:
                    stop("%s: a function the library calls with a list of items of the kind '%s' has no form in Rust yet" % (where, item["kind"]))
            else:
                arguments.append(self.from_sys(described, name, where))
        # What the code gave, in the form of C: an object and a text become the library's.
        kind = returns["kind"]
        if kind == "void":
            crossing.made = None
        elif kind == "string":
            crossing.made = "runtime::string(&returned)"
        elif kind == "object" and returns.get("nullable"):
            crossing.made = "returned.map_or(core::ptr::null_mut(), |object| core::mem::ManuallyDrop::new(object).as_sys())"
        elif kind == "object":
            crossing.made = "core::mem::ManuallyDrop::new(returned).as_sys()"
        else:
            crossing.made = self.to_sys(returns, "returned", where)
        return crossing

    def emit_callback(self, out, callback):
        """What makes the callback of the C ABI from a closure."""
        where, c_name = callback["cName"], callback["cName"]
        closure = self.closure_type(callback, where)
        signature = ", ".join("%s: %s" % (ident(c["name"]), self.sys_type(c["type"], where)) for c in callback["c"]["parameters"])
        returned = self.sys_type(callback["c"]["returns"], where)
        arrow = "" if returned == "()" else " -> " + returned
        crossing = self.crossing(callback["parameters"], callback["returns"], where)
        prepare, arguments, made, fallback, leave = crossing.prepare, crossing.arguments, crossing.made, crossing.fallback, crossing.leave
        run = crossing.run

        if callback["lifetime"] == "retained":
            out.append("/// The callback the library keeps for a closure: the closure is held until the library lets")
            out.append("/// the callback go. A panic of the closure is reported and does not cross into the library.")
            out.append("fn %s(body: Box<dyn %s>) -> sys::%s {" % (self.keeper(callback), closure, c_name))
            out.append("    unsafe extern \"C\" fn invoke(%s)%s {" % (signature, arrow))
            out.append("        if context.is_null() {")
            out.append("            %s" % leave)
            out.append("        }")
            out.extend("        " + line for line in prepare)
            out.append("        let body = unsafe { &*(context as *const Box<dyn %s>) };" % closure)
            out.extend(crossing.guarded("body(%s)" % ", ".join(arguments), "        "))
            out.append("    }")
            out.append("    unsafe extern \"C\" fn release(context: *mut c_void) {")
            out.append("        if !context.is_null() {")
            out.append("            runtime::guarded(|| drop(unsafe { Box::from_raw(context as *mut Box<dyn %s>) }));" % closure)
            out.append("        }")
            out.append("    }")
            out.append("    sys::%s { context: Box::into_raw(Box::new(body)) as *mut c_void, invoke: Some(invoke), release: Some(release) }" % c_name)
            out.append("}")
        else:
            out.append("/// A closure the library calls before the function it is passed to returns. A panic of the")
            out.append("/// closure does not cross into the library: it goes on when the library has returned.")
            out.append("struct %s<'a> {" % self.scope(callback))
            out.append("    body: &'a mut dyn %s," % closure)
            out.append("    panic: Option<Box<dyn core::any::Any + Send>>,")
            out.append("}")
            out.append("")
            out.append("impl %s<'_> {" % self.scope(callback))
            out.append("    fn callback(&mut self) -> sys::%s {" % c_name)
            out.append("        unsafe extern \"C\" fn invoke(%s)%s {" % (signature, arrow))
            out.append("            if context.is_null() {")
            out.append("                %s" % leave)
            out.append("            }")
            out.extend("            " + line for line in prepare)
            out.append("            let scope = unsafe { &mut *(context as *mut %s) };" % self.scope(callback))
            out.append("            if scope.panic.is_some() {")
            out.append("                %s" % leave)
            out.append("            }")
            called = "(scope.body)(%s)" % ", ".join(arguments)
            if made:
                out.append("            let (answer, panic) = runtime::caught_or(%s, || {" % fallback)
                out.extend("                " + line for line in run(called))
                out.append("            });")
                out.append("            scope.panic = panic;")
                out.append("            answer")
            else:
                body = run(called)
                if len(body) == 1:
                    out.append("            scope.panic = runtime::caught(|| %s);" % body[0][:-1])
                else:
                    out.append("            scope.panic = runtime::caught(|| {")
                    out.extend("                " + line for line in body)
                    out.append("            });")
            out.append("        }")
            out.append("        sys::%s { context: self as *mut Self as *mut c_void, invoke: Some(invoke) }" % c_name)
            out.append("    }")
            out.append("")
            out.append("    fn finish(self) {")
            out.append("        if let Some(panic) = self.panic {")
            out.append("            std::panic::resume_unwind(panic);")
            out.append("        }")
            out.append("    }")
            out.append("}")
        out.append("")

    @staticmethod
    def methods_trait(protocol):
        return protocol["name"] + "Methods"

    @staticmethod
    def methods_table(protocol):
        return "table_of_%s_methods" % snake(protocol["name"])

    def emit_protocol(self, out, protocol):
        """A class the code of a caller derives from: a trait with its methods, each the one of
        the class of the library until it is written, and the table of the C ABI whose functions
        call them."""
        name, trait = protocol["class"], self.methods_trait(protocol)
        if not protocol.get("object"):
            stop("%s: a class a caller derives from whose methods are not given the object has no form in Rust yet" % name)
        view = ident(snake(protocol["object"]))
        out.append("/// The methods of a %s of one's own: a structure that has this trait is what" % name)
        out.append("/// [`%s::with_methods`] makes a %s of. Every method is given the %s — the structure keeps" % (name, name, name))
        out.append("/// no reference to it, the %s keeps the structure — and is the method of %s itself until" % (name, name))
        out.append("/// it is written: `%s.base_…` is the rest of its work. The library calls a method while" % view)
        out.append("/// another one runs (a view that takes the focus in its `pointer_down` is told so before that")
        out.append("/// returns): the methods take `&self`, and what they change is in a `Cell` or a `RefCell`.")
        derived = sorted({method["class"] for method in protocol["methods"]} - {name})
        if derived:
            classes = " or ".join("[`%s`]" % found for found in derived)
            out.append("/// The methods given a %s are called for one alone: for an object of a class derived from it" % classes)
            out.append("/// ([`%s::derived`])." % name)
        out.append("pub trait %s: 'static {" % trait)
        for index, method in enumerate(protocol["methods"]):
            where = "%s.%s" % (trait, method["name"])
            member = ident(method["cName"])
            held = ident(snake(method["object"]))
            parameters = ["&self", "%s: &%s" % (held, method["class"])]
            parameters += ["%s: %s" % (ident(snake(parameter["name"])), self.called_type(parameter, where)) for parameter in method["parameters"]]
            returns = self.rust_type(method["returns"], where, "return")
            arrow = "" if returns == "()" else " -> " + returns
            if index:
                out.append("")
            out.extend(doc(method["doc"], "    "))
            if "base" not in method:
                # The class has no such method of its own: the trait asks for it.
                out.append("    fn %s(%s)%s;" % (member, ", ".join(parameters), arrow))
                continue
            base = self.local_name(method["base"]["cName"], self.classes[method["class"]]["cPrefix"], where)
            out.append("    fn %s(%s)%s {" % (member, ", ".join(parameters), arrow))
            out.append("        %s.%s(%s)" % (held, base, ", ".join(ident(snake(parameter["name"])) for parameter in method["parameters"])))
            out.append("    }")
        out.append("}")
        out.append("")
        out.append("/// The methods of a %s written in Rust as the C ABI has them: each calls the method of the" % name)
        out.append("/// structure the %s was made with. A panic of a method is reported and does not cross into" % name)
        out.append("/// the library.")
        out.append("fn %s<Methods: %s>() -> sys::%s {" % (self.methods_table(protocol), trait, protocol["cName"]))
        for method in protocol["methods"]:
            where = "%s.%s" % (trait, method["name"])
            c = method["c"]
            # The first is the `self` of the table: the structure, as the library keeps it.
            signature = ["context: *mut c_void"] + ["%s: %s" % (ident(p["name"]), self.sys_type(p["type"], where)) for p in c["parameters"][1:]]
            returned = self.sys_type(c["returns"], where)
            crossing = self.crossing([{"name": method["object"], "type": {"kind": "object", "class": method["class"]}}] + method["parameters"], method["returns"], where)
            out.append("    unsafe extern \"C\" fn %s<Methods: %s>(%s)%s {" % (
                ident(method["cName"]), trait, ", ".join(signature), "" if returned == "()" else " -> " + returned))
            out.append("        let Some(methods) = (unsafe { runtime::Made::<Methods>::at(context) }) else { %s };" % crossing.leave)
            out.extend("        " + line for line in crossing.prepare)
            out.extend(crossing.guarded("methods.%s(%s)" % (ident(method["cName"]), ", ".join(crossing.arguments)), "        "))
            out.append("    }")
        out.append("    sys::%s {" % protocol["cName"])
        for method in protocol["methods"]:
            out.append("        %s: Some(%s::<Methods>)," % (ident(method["cName"]), ident(method["cName"])))
        out.append("    }")
        out.append("}")
        out.append("")

    def emit_made(self, out, entry, taken):
        """What the class of the library has for the objects made from methods: the constructor,
        the way back to the methods, and each method as the class itself has it."""
        protocol = self.made.get(entry["name"])
        if not protocol:
            return
        name, c_name, trait = entry["name"], entry["cName"], self.methods_trait(protocol)
        self.declare(protocol["create"], [
            ("methods", "*const %s" % protocol["cName"]), ("self", "*mut c_void"),
            ("release", "Option<unsafe extern \"C\" fn(*mut c_void)>")], "*mut %s" % c_name)
        self.declare(protocol["self"], [("self", "*const %s" % c_name)], "*mut c_void")
        plain = [operation["cName"] for operation in entry["constructors"] if not operation["parameters"]]
        if "begin" not in protocol or not plain:
            stop("%s: a class a caller derives from has no form in Rust without a constructor of no arguments and a "
                 "function that lays the methods over an object of a class derived from it" % name)
        self.declare(protocol["begin"], [
            ("methods", "*const %s" % protocol["cName"]), ("self", "*mut c_void"),
            ("release", "Option<unsafe extern \"C\" fn(*mut c_void)>")], "()")
        for member in ("with_methods", "derived", "methods"):
            if member in taken:
                stop("%s: a member of the class is named '%s', as what this generator gives it" % (name, member))
            taken.add(member)
        out.append("")
        out.append("    /// A %s of one's own: its methods are the ones of `methods`, a structure the %s keeps for" % (name, name))
        out.append("    /// as long as it lives.")
        out.append("    #[track_caller]")
        out.append("    pub fn with_methods<Methods: %s>(methods: Methods) -> %s {" % (trait, name))
        out.append("        runtime::verified();")
        out.append("        let table = %s::<Methods>();" % self.methods_table(protocol))
        out.append("        let made = unsafe { sys::%s(&table, runtime::Made::keep(methods), Some(runtime::Made::<Methods>::release)) };" % protocol["create"])
        out.append("        unsafe { %s::from_owned(runtime::owned(made)) }" % name)
        out.append("    }")
        out.append("")
        out.append("    /// An object of a class derived from %s that is one's own — a `Button` whose methods are the" % name)
        out.append("    /// ones of `methods`, a structure the object keeps for as long as it lives. `make` makes the")
        out.append("    /// object with a constructor of its class, that one call of the library and no other:")
        out.append("    /// `%s::derived(methods, || Button::with_title(\"Play\"))`. The methods are given the object as a" % name)
        out.append("    /// `%s`, and `base_…` of it is the method of its class." % name)
        out.append("    #[track_caller]")
        out.append("    pub fn derived<Class, Methods>(methods: Methods, make: impl FnOnce() -> Class) -> Class")
        out.append("    where")
        out.append("        Class: Clone + Into<%s>," % name)
        out.append("        Methods: %s," % trait)
        out.append("    {")
        out.append("        /// Takes what was begun, when `make` made nothing with it: no later object is made so.")
        out.append("        struct Begun;")
        out.append("        impl Drop for Begun {")
        out.append("            fn drop(&mut self) {")
        out.append("                unsafe { sys::%s(sys::%s()) };" % (self.root(name)["lifetime"]["release"], plain[0]))
        out.append("            }")
        out.append("        }")
        out.append("        runtime::verified();")
        out.append("        let table = %s::<Methods>();" % self.methods_table(protocol))
        out.append("        let kept = runtime::Made::keep(methods);")
        out.append("        unsafe { sys::%s(&table, kept, Some(runtime::Made::<Methods>::release)) };" % protocol["begin"])
        out.append("        runtime::check();")
        out.append("        let begun = Begun;")
        out.append("        let object = make();")
        out.append("        let made: %s = object.clone().into();" % name)
        out.append("        if unsafe { sys::%s(made.as_sys()) } != kept {" % protocol["self"])
        out.append("            panic!(\"%s: `make` gave another object than the first it made\");" % self.library)
        out.append("        }")
        out.append("        core::mem::forget(begun);")
        out.append("        object")
        out.append("    }")
        out.append("")
        out.append("    /// The methods a %s of one's own was made with, when they are of this type; `None` for" % name)
        out.append("    /// any other %s." % name)
        out.append("    #[track_caller]")
        out.append("    pub fn methods<Methods: %s>(&self) -> Option<&Methods> {" % trait)
        out.append("        let made = unsafe { sys::%s(self.as_sys()) };" % protocol["self"])
        out.append("        runtime::check();")
        out.append("        unsafe { runtime::Made::<Methods>::at(made) }")
        out.append("    }")

    def emit_bases(self, out, entry, taken):
        """The methods of a class that are in the table of one's own, each as the class itself has it."""
        name = entry["name"]
        for method in [found for protocol in self.made.values() for found in protocol["methods"]]:
            if method["class"] != name or "base" not in method:
                continue
            where = "%s.%s" % (name, method["base"]["name"])
            member = self.local_name(method["base"]["cName"], entry["cPrefix"], where)
            if member in taken:
                stop("%s: two members of the class are named '%s' in Rust" % (where, member))
            taken.add(member)
            out.append("")
            self.function(out, "    ", method["base"], member, entry, where, False)

    def emit_members(self, out, entry, taken, verify=False):
        """The constants, the parts, the properties and the methods of a class or of a structure;
        the fields of a structure of Rust are left out — it has them as they are."""
        name = entry["name"]
        plain = entry["kind"] == "struct" or bool(entry.get("record"))

        def take(member, where):
            if member in taken:
                stop("%s: two members of the class are named '%s' in Rust" % (where, member))
            taken.add(member)

        def gap():
            if out[-1] != "" and not out[-1].endswith("{"):
                out.append("")

        for constant in entry.get("constants", []):
            member = ident(snake(constant["name"]))
            take(member, "%s.%s" % (name, constant["name"]))
            gap()
            self.constant(out, "    ", constant, member, "%s.%s" % (name, constant["name"]))
        for part in entry.get("parts", []):
            member = ident(snake(part["name"]))
            take(member, "%s.%s" % (name, part["name"]))
            gap()
            out.extend(doc(part["doc"], "    "))
            out.append("    pub fn %s(&self) -> %s<'_> {" % (member, part["class"]))
            out.append("        %s { owner: self }" % part["class"])
            out.append("    }")
        for found in entry.get("properties", []):
            if plain and "field" in found["getter"]["cpp"]:
                continue
            where = "%s.%s" % (name, found["name"])
            getter = self.getter_name(entry, found)
            take(getter, where)
            gap()
            self.function(out, "    ", dict(found["getter"], doc=found["doc"]), getter, entry, where, verify)
            if found["setter"]:
                setter = self.local_name(found["setter"]["cName"], entry["cPrefix"], where)
                take(setter, where)
                out.append("")
                self.function(out, "    ", dict(found["setter"], doc=found["doc"]), setter, entry, where, verify)
        for operation in entry.get("methods", []):
            if plain and "field" in operation["cpp"]:
                continue
            where = "%s.%s" % (name, operation["name"])
            member = self.local_name(operation["cName"], entry["cPrefix"], where)
            take(member, where)
            gap()
            self.function(out, "    ", operation, member, entry, where, verify)
            self.clearing(out, "    ", operation, member, entry, where, verify, taken)

    def emit_constructors(self, out, entry, taken):
        name = entry["name"]
        for operation in entry["constructors"]:
            where = "%s.new" % name
            member = self.constructor_name(entry, operation)
            if member in taken:
                stop("%s: two constructors of the class are named '%s' in Rust" % (name, member))
            taken.add(member)
            made = dict(operation, returns={"kind": "value" if entry["kind"] == "value" else "object", "class": name})
            out.append("")
            self.function(out, "    ", made, member, None, where, True)

    def emit_default(self, out, entry):
        """A class made without arguments is made by `Default` too."""
        if any(not operation["parameters"] and self.constructor_name(entry, operation) == "new" for operation in entry["constructors"]):
            name = entry["name"]
            out.append("impl Default for %s {" % name)
            out.append("    fn default() -> %s {" % name)
            out.append("        %s::new()" % name)
            out.append("    }")
            out.append("}")
            out.append("")

    def emit_value(self, out, entry):
        """A value the library keeps behind a reference: a copy this structure owns."""
        name, c_name, lifetime = entry["name"], entry["cName"], entry["lifetime"]
        # A value the library forbids the copy of has one owner: it is not cloned.
        unique = bool(entry.get("unique"))
        if not unique:
            self.declare(lifetime["copy"], [("self", "*const %s" % c_name)], "*mut %s" % c_name)
        self.declare(lifetime["release"], [("self", "*mut %s" % c_name)], "()")
        out.extend(doc(entry["doc"]))
        out.append("#[derive(Debug)]")
        out.append("pub struct %s {" % name)
        out.append("    handle: NonNull<sys::%s>," % c_name)
        out.append("}")
        out.append("")
        out.append("impl %s {" % name)
        out.append("    pub(crate) unsafe fn from_owned(handle: NonNull<sys::%s>) -> %s {" % (c_name, name))
        out.append("        %s { handle }" % name)
        out.append("    }")
        out.append("")
        out.append("    pub(crate) fn as_sys(&self) -> *mut sys::%s {" % c_name)
        out.append("        self.handle.as_ptr()")
        out.append("    }")
        taken = {"from_owned", "as_sys", "clone", "drop", "default"}
        self.emit_constructors(out, entry, taken)
        self.emit_members(out, entry, taken)
        out.append("}")
        out.append("")
        if not unique:
            out.append("impl Clone for %s {" % name)
            out.append("    fn clone(&self) -> %s {" % name)
            out.append("        unsafe { %s::from_owned(runtime::owned(sys::%s(self.as_sys()))) }" % (name, lifetime["copy"]))
            out.append("    }")
            out.append("}")
            out.append("")
        out.append("impl Drop for %s {" % name)
        out.append("    fn drop(&mut self) {")
        out.append("        unsafe { sys::%s(self.as_sys()) };" % lifetime["release"])
        out.append("    }")
        out.append("}")
        out.append("")
        self.emit_default(out, entry)

    def emit_record(self, out, entry):
        """A value whose fields are all of it: a structure of Rust with the fields. It crosses
        the border as a copy behind a reference — made, written field by field and let go around
        a call, read field by field after one."""
        name, c_name, lifetime, where = entry["name"], entry["cName"], entry["lifetime"], entry["name"]
        operations = {operation["cName"]: operation for operation in self.operations_of(entry)}
        default = [operation for operation in entry["constructors"] if not operation["parameters"]]
        if not default:
            stop("%s: a value with fields is made without arguments first, and the library declares no such constructor" % where)
        create = default[0]["cName"]
        self.declare(create, [], "*mut %s" % c_name)
        self.declare(lifetime["release"], [("self", "*mut %s" % c_name)], "()")
        fields = [(ident(snake(field["name"])), self.rust_type(field["type"], where, "return"), field) for field in entry["fields"]]
        taken = {field_name for field_name, _, _ in fields} | {"from_owned", "read", "write", "bridged", "clone", "default"}
        if len(taken) != len(fields) + 6:
            stop("%s: two fields have one name in Rust" % where)
        handle = Passed()
        handle.arguments = ["handle"]
        out.extend(doc(entry["doc"]))
        out.append("#[derive(Clone%s)]" % ("" if self.keeps_closures(name) else ", Debug"))
        out.append("pub struct %s {" % name)
        for field_name, field_type, field in fields:
            out.extend(doc(field["doc"], "    "))
            if not field["getter"]:
                out.append("    /// (Set here and never read back: a value the library gave has none.)")
            out.append("    pub %s: %s," % (field_name, field_type))
        out.append("}")
        out.append("")
        out.append("impl %s {" % name)
        out.append("    /// As the library makes it when nothing is said.")
        out.append("    #[track_caller]")
        out.append("    pub fn new() -> %s {" % name)
        out.append("        runtime::verified();")
        out.append("        unsafe { %s::from_owned(runtime::owned(sys::%s())) }" % (name, create))
        out.append("    }")
        taken.add("new")
        for operation in entry["constructors"]:
            if not operation["parameters"]:
                continue
            member = self.constructor_name(entry, operation)
            if member in taken:
                stop("%s: two constructors of the value are named '%s' in Rust" % (name, member))
            taken.add(member)
            out.append("")
            self.function(out, "    ", dict(operation, returns={"kind": "value", "class": name}), member, None, "%s.%s" % (where, member), True)
        out.append("")
        out.append("    /// The value behind a reference of the C ABI the caller owns: read, and the reference let go.")
        out.append("    #[track_caller]")
        out.append("    pub(crate) unsafe fn from_owned(handle: NonNull<sys::%s>) -> %s {" % (c_name, name))
        out.append("        let made = unsafe { %s::read(handle.as_ptr()) };" % name)
        out.append("        unsafe { sys::%s(handle.as_ptr()) };" % lifetime["release"])
        out.append("        made")
        out.append("    }")
        out.append("")
        out.append("    /// The value behind a reference of the C ABI that stays with its owner.")
        out.append("    #[track_caller]")
        out.append("    pub(crate) unsafe fn read(%shandle: *const sys::%s) -> %s {" % ("" if any(field["getter"] for field in entry["fields"]) else "_", c_name, name))
        out.append("        %s {" % name)
        for field_name, _, field in fields:
            if not field["getter"]:
                out.append("            %s: None," % field_name)
                continue
            lines = self.call(operations[field["getter"]], handle, "%s.%s" % (where, field["name"]))
            out.append("            %s: {" % field_name)
            out.extend("                " + line for line in lines)
            out.append("            },")
        out.append("        }")
        out.append("    }")
        out.append("")
        out.append("    /// A copy in the form of the C ABI, for the time of a call: let go with what is returned.")
        out.append("    #[track_caller]")
        out.append("    pub(crate) fn bridged(&self) -> runtime::Lent<sys::%s> {" % c_name)
        out.append("        let lent = runtime::Lent::new(runtime::owned(unsafe { sys::%s() }).as_ptr(), sys::%s);" % (create, lifetime["release"]))
        out.append("        unsafe { self.write(lent.handle) };")
        out.append("        lent")
        out.append("    }")
        out.append("")
        out.append("    /// Writes the fields into a value of the C ABI.")
        out.append("    #[track_caller]")
        out.append("    pub(crate) unsafe fn write(&self, handle: *mut sys::%s) {" % c_name)
        for field_name, _, field in fields:
            if not field["setter"]:
                stop("%s.%s: a field of a value that is read and not written has no form in Rust" % (where, field["name"]))
            setter = operations[field["setter"]]
            parameter = setter["parameters"][0]
            described = parameter["type"]
            written = "self.%s" % field_name
            if described["kind"] in ("object", "value", "borrowed") and described.get("nullable") and not (
                    described["kind"] == "value" and self.is_record(described["class"])):
                written += ".as_ref()"  # a reference to what the field holds, if it holds one
            held = dict(setter, parameters=[dict(parameter, held=True)])
            out.extend("        " + line for line in self.call(held, handle, "%s.%s" % (where, field["name"]), {parameter["name"]: written}))
        out.append("    }")
        self.emit_members(out, entry, taken)
        out.append("}")
        out.append("")
        out.append("impl Default for %s {" % name)
        out.append("    /// As the library makes it when nothing is said.")
        out.append("    fn default() -> %s {" % name)
        out.append("        %s::new()" % name)
        out.append("    }")
        out.append("}")
        out.append("")

    def emit_part(self, out, entry):
        """A part of an object: the object, and what the part of it does."""
        name, owner = entry["name"], self.classes[entry["owner"]]
        lifetime = "" if owner["kind"] != "part" else "<'a>"
        out.extend(doc(entry["doc"]))
        out.append("#[derive(Clone, Copy)]")
        out.append("pub struct %s<'a> {" % name)
        out.append("    owner: &'a %s%s," % (owner["name"], lifetime))
        out.append("}")
        out.append("")
        out.append("impl<'a> %s<'a> {" % name)
        out.append("    /// The %s this is a part of (its `%s`)." % (owner["name"], snake(entry["accessor"])))
        out.append("    pub fn owner(&self) -> &'a %s%s {" % (owner["name"], lifetime))
        out.append("        self.owner")
        out.append("    }")
        out.append("")
        out.append("    pub(crate) fn as_sys(&self) -> *mut sys::%s {" % self.holder(entry)["cName"])
        out.append("        self.owner.as_sys()")
        out.append("    }")
        self.emit_members(out, entry, {"owner", "as_sys"})
        out.append("}")
        out.append("")

    def emit_borrowed(self, out, entry):
        """An object the library owns and lends: its address. A call through one whose owner is
        gone is an error of the call."""
        name, c_name = entry["name"], entry["cName"]
        out.extend(doc(entry["doc"]))
        if entry["doc"]:
            out.append("///")
        out.append("/// The library owns it: a `%s` is its address, copied freely, and a call through one whose" % name)
        out.append("/// owner is gone is refused.")
        out.append("#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]")
        out.append("pub struct %s {" % name)
        out.append("    handle: NonNull<sys::%s>," % c_name)
        out.append("}")
        out.append("")
        out.append("impl %s {" % name)
        out.append("    pub(crate) unsafe fn from_lent(handle: NonNull<sys::%s>) -> %s {" % (c_name, name))
        out.append("        %s { handle }" % name)
        out.append("    }")
        out.append("")
        out.append("    pub(crate) fn as_sys(&self) -> *mut sys::%s {" % c_name)
        out.append("        self.handle.as_ptr()")
        out.append("    }")
        out.append("")
        out.append("    /// For the host of the interface: the address the library knows the object by (`%s *`)." % c_name)
        out.append("    pub fn as_raw(&self) -> *mut c_void {")
        out.append("        self.handle.as_ptr() as *mut c_void")
        out.append("    }")
        out.append("")
        out.append("    /// For the host of the interface: the object at an address the library gave (`%s *`, not null)." % c_name)
        out.append("    ///")
        out.append("    /// # Safety")
        out.append("    ///")
        out.append("    /// `handle` is the address of an object of this class the library gave.")
        out.append("    pub unsafe fn from_raw(handle: *mut c_void) -> %s {" % name)
        out.append("        runtime::verified();")
        out.append("        %s { handle: NonNull::new(handle as *mut sys::%s).expect(\"%s: an address of no object\") }" % (name, c_name, self.library))
        out.append("    }")
        self.emit_members(out, entry, {"from_lent", "as_sys", "as_raw", "from_raw"})
        out.append("}")
        out.append("")

    def emit_object(self, out, entry):
        """A class of the library: a structure of Rust is one reference to an object of it. A
        derived class holds its base and dereferences to it, so what a base class has is called
        on it, and it is passed where the base class is asked for."""
        name, c_name, base = entry["name"], entry["cName"], entry["base"]
        root = self.root(name)
        lifetime = root["lifetime"]
        taken = {"from_owned", "as_sys", "clone", "drop", "default", "deref", "from", "try_from"}
        out.extend(doc(entry["doc"]))
        if not base:
            self.declare(lifetime["retain"], [("self", "*const %s" % c_name)], "*mut %s" % c_name)
            self.declare(lifetime["release"], [("self", "*mut %s" % c_name)], "()")
            self.declare(lifetime["className"], [("self", "*const %s" % c_name)], "*const c_char")
            self.declare(lifetime["identity"], [("self", "*const %s" % c_name)], "u64")
            taken |= {"class_name", "is_same", "from_raw", "as_raw", "into_raw"}
            out.append("#[derive(Debug)]")
            out.append("pub struct %s {" % name)
            out.append("    handle: NonNull<sys::%s>," % c_name)
            out.append("}")
            out.append("")
            out.append("impl %s {" % name)
            out.append("    pub(crate) unsafe fn from_owned(handle: NonNull<sys::%s>) -> %s {" % (c_name, name))
            out.append("        %s { handle }" % name)
            out.append("    }")
            out.append("")
            out.append("    pub(crate) fn as_sys(&self) -> *mut sys::%s {" % c_name)
            out.append("        self.handle.as_ptr()")
            out.append("    }")
            out.append("")
            out.append("    /// The name of the class of the object, the nearest one this crate has: `\"%s\"` for one that" % name)
            out.append("    /// is of none of the classes derived from it.")
            out.append("    #[track_caller]")
            out.append("    pub fn class_name(&self) -> &'static str {")
            out.append("        let name = unsafe { sys::%s(self.as_sys()) };" % lifetime["className"])
            out.append("        runtime::check();")
            out.append("        runtime::name(name)")
            out.append("    }")
            out.append("")
            out.append("    /// Whether the two stand for the same object of the library: a `%s` is a reference, and the" % name)
            out.append("    /// library may be asked for the same object twice.")
            out.append("    #[track_caller]")
            out.append("    pub fn is_same(&self, other: &%s) -> bool {" % name)
            out.append("        let same = unsafe { sys::%s(self.as_sys()) == sys::%s(other.as_sys()) };" % (lifetime["identity"], lifetime["identity"]))
            out.append("        runtime::check();")
            out.append("        same")
            out.append("    }")
            out.append("")
            out.append("    /// For the host of the interface: the reference of the C ABI this value owns (`%s *`)." % c_name)
            out.append("    pub fn as_raw(&self) -> *mut c_void {")
            out.append("        self.handle.as_ptr() as *mut c_void")
            out.append("    }")
            out.append("")
            out.append("    /// For the host of the interface: the reference, for the host to own — released there,")
            out.append("    /// once, by `%s`." % lifetime["release"])
            out.append("    pub fn into_raw(self) -> *mut c_void {")
            out.append("        core::mem::ManuallyDrop::new(self).handle.as_ptr() as *mut c_void")
            out.append("    }")
            out.append("")
            out.append("    /// For the host of the interface: takes a reference the caller owns (`%s *`, not null)." % c_name)
            out.append("    ///")
            out.append("    /// # Safety")
            out.append("    ///")
            out.append("    /// `handle` is a reference of the C ABI of this library that nothing else releases.")
            out.append("    pub unsafe fn from_raw(handle: *mut c_void) -> %s {" % name)
            out.append("        runtime::verified();")
            out.append("        %s { handle: NonNull::new(handle as *mut sys::%s).expect(\"%s: a reference to no object\") }" % (name, c_name, self.library))
            out.append("    }")
        else:
            out.append("#[derive(Clone, Debug)]")
            out.append("#[repr(transparent)]")
            out.append("pub struct %s(%s);" % (name, base))
            out.append("")
            out.append("impl %s {" % name)
            out.append("    pub(crate) unsafe fn from_owned(handle: NonNull<sys::%s>) -> %s {" % (c_name, name))
            out.append("        %s(unsafe { %s::from_owned(handle.cast()) })" % (name, base))
            out.append("    }")
            out.append("")
            out.append("    pub(crate) fn as_sys(&self) -> *mut sys::%s {" % c_name)
            out.append("        self.0.as_sys() as *mut sys::%s" % c_name)
            out.append("    }")
        self.emit_constructors(out, entry, taken)
        self.emit_made(out, entry, taken)
        self.emit_bases(out, entry, taken)
        self.emit_members(out, entry, taken)
        out.append("}")
        out.append("")
        if not base:
            out.append("impl Clone for %s {" % name)
            out.append("    /// One more reference to the same object.")
            out.append("    fn clone(&self) -> %s {" % name)
            out.append("        unsafe { %s::from_owned(runtime::owned(sys::%s(self.as_sys()))) }" % (name, lifetime["retain"]))
            out.append("    }")
            out.append("}")
            out.append("")
            out.append("impl Drop for %s {" % name)
            out.append("    fn drop(&mut self) {")
            out.append("        unsafe { sys::%s(self.as_sys()) };" % lifetime["release"])
            out.append("    }")
            out.append("}")
            out.append("")
        else:
            out.append("impl core::ops::Deref for %s {" % name)
            out.append("    type Target = %s;" % base)
            out.append("")
            out.append("    fn deref(&self) -> &%s {" % base)
            out.append("        &self.0")
            out.append("    }")
            out.append("}")
            out.append("")
            # A class is each of its base classes, and a base class may be the class: the nearest
            # class the library has for the object says.
            names = [name] + [derived["name"] for derived in self.descendants(name)]
            path = ""
            for ancestor in self.ancestors(name):
                path += ".0"
                out.append("impl From<%s> for %s {" % (name, ancestor["name"]))
                out.append("    fn from(object: %s) -> %s {" % (name, ancestor["name"]))
                out.append("        object%s" % path)
                out.append("    }")
                out.append("}")
                out.append("")
                wrapped = "object"
                for step in reversed([name] + [between["name"] for between in self.ancestors(name)][: path.count(".") - 1]):
                    wrapped = "%s(%s)" % (step, wrapped)
                out.append("impl TryFrom<%s> for %s {" % (ancestor["name"], name))
                out.append("    type Error = %s;" % ancestor["name"])
                out.append("")
                out.append("    /// The object as the class it is of; the object itself when it is of another one.")
                out.append("    fn try_from(object: %s) -> Result<%s, %s> {" % (ancestor["name"], name, ancestor["name"]))
                out.append("        if matches!(object.class_name(), %s) {" % " | ".join("\"%s\"" % known for known in names))
                out.append("            Ok(%s)" % wrapped)
                out.append("        } else {")
                out.append("            Err(object)")
                out.append("        }")
                out.append("    }")
                out.append("}")
                out.append("")
        self.emit_default(out, entry)

    def emit_namespace(self, out, namespace):
        """A namespace of functions: an enum without cases, its functions associated with it."""
        name = namespace["name"]
        out.extend(doc(namespace["doc"]))
        out.append("pub enum %s {}" % name)
        out.append("")
        out.append("impl %s {" % name)
        taken = set()
        for index, operation in enumerate(namespace["constants"] + namespace["functions"]):
            where = "%s.%s" % (name, operation["name"])
            member = self.local_name(operation["cName"], namespace["cPrefix"], where)
            if member in taken:
                stop("%s: two functions of the namespace are named '%s' in Rust" % (where, member))
            taken.add(member)
            if index:
                out.append("")
            if index < len(namespace["constants"]):
                self.constant(out, "    ", operation, member, where)
            else:
                self.function(out, "    ", operation, member, None, where, True)
                self.clearing(out, "    ", operation, member, None, where, True, taken)
        out.append("}")
        out.append("")

    def emit_function(self, out, operation):
        where = operation["name"]
        self.function(out, "", operation, self.local_name(operation["cName"], self.abi["prefix"], where), None, where, True)
        out.append("")

    # ---------------------------------------------------------------- the C ABI

    def emit_sys(self, out):
        """The C ABI as Rust declares it: the types by their names in C, and the functions the
        source above calls."""
        d, runtime = self.d, self.runtime_names
        functions = runtime["functions"]
        for function in functions.values():
            self.declare_described(function["cName"], function["c"], function["cName"])
        out.append("/// The C ABI of the library (%s), as Rust declares it: the types by their names in C and the" % self.abi["header"])
        out.append("/// functions this crate calls.")
        out.append("pub(crate) mod sys {")
        out.append("    use core::ffi::{c_char, c_void};")
        out.append("")
        out.append("    #[repr(C)]")
        out.append("    #[derive(Clone, Copy)]")
        out.append("    pub struct %s {" % runtime["string"]["cName"])
        out.append("        pub bytes: *const c_char,")
        out.append("        pub length: usize,")
        out.append("    }")
        out.append("")
        out.append("    pub type %s = i32;" % runtime["error"]["cName"])
        for enum in d["enums"]:
            out.append("    pub type %s = %s;" % (enum["cName"], NUMBERS[enum["underlying"]]))
        for handle in d["handles"]:
            out.append("    pub type %s = %s;" % (handle["cName"], NUMBERS[handle["underlying"]]))
        # The types of other libraries the functions below are declared with, as their headers
        # declare them.
        for imported in self.imports:
            for enum in imported["enums"]:
                out.append("    pub type %s = %s;" % (enum["cName"], NUMBERS[enum["underlying"]]))
        for struct in [struct for imported in self.imports for struct in imported["structs"]] + d["structs"]:
            out.append("")
            out.append("    #[repr(C)]")
            out.append("    #[derive(Clone, Copy)]")
            out.append("    pub struct %s {" % struct["cName"])
            for field in struct["fields"]:
                out.append("        pub %s: %s," % (ident(field["name"]), self.sys_field(field["type"], struct["name"])))
            out.append("    }")
        for listed in d["lists"]:
            out.append("")
            out.append("    #[repr(C)]")
            out.append("    #[derive(Clone, Copy)]")
            out.append("    pub struct %s {" % listed["cName"])
            out.append("        pub items: *mut %s," % self.sys_field(listed["of"], listed["name"]))
            out.append("        pub count: usize,")
            out.append("    }")
        for entry in d["classes"]:
            if entry["kind"] == "part":
                continue  # a part has the reference of its object
            out.append("")
            out.append("    #[repr(C)]")
            out.append("    pub struct %s {" % entry["cName"])
            out.append("        _opaque: [u8; 0],")
            out.append("    }")
        for callback in d["callbacks"]:
            where = callback["cName"]
            parameters = ", ".join(self.sys_type(parameter["type"], where, "") for parameter in callback["c"]["parameters"])
            returned = self.sys_type(callback["c"]["returns"], where, "")
            out.append("")
            out.append("    #[repr(C)]")
            out.append("    #[derive(Clone, Copy)]")
            out.append("    pub struct %s {" % callback["cName"])
            out.append("        pub context: *mut c_void,")
            out.append("        pub invoke: Option<unsafe extern \"C\" fn(%s)%s>," % (parameters, "" if returned == "()" else " -> " + returned))
            if callback["lifetime"] == "retained":
                out.append("        pub release: Option<unsafe extern \"C\" fn(*mut c_void)>,")
            out.append("    }")
        # A class the code of the user implements: the table of its functions, for the sources of
        # the crate written by hand.
        for protocol in d["protocols"]:
            where = protocol["name"]
            out.append("")
            out.append("    #[repr(C)]")
            out.append("    #[derive(Clone, Copy)]")
            out.append("    pub struct %s {" % protocol["cName"])
            for method in protocol["methods"]:
                parameters = ", ".join(self.sys_type(parameter["type"], where, "") for parameter in method["c"]["parameters"])
                returns = self.sys_type(method["c"]["returns"], where, "")
                out.append("        pub %s: Option<unsafe extern \"C\" fn(%s)%s>," % (ident(method["cName"]), parameters, "" if returns == "()" else " -> " + returns))
            out.append("    }")
        out.append("")
        out.append("    unsafe extern \"C\" {")
        for declaration in self.externs.values():
            out.append("        %s" % declaration)
        out.append("    }")
        out.append("}")

    def source(self):
        d = self.d
        body = []
        if d["enums"]:
            body.append("// ---- Enums")
            body.append("")
        for enum in d["enums"]:
            self.emit_enum(body, enum)
        if d["handles"]:
            body.append("// ---- Handles")
            body.append("")
            self.emit_handles(body)
        if d["structs"]:
            body.append("// ---- Structures")
            body.append("")
        for struct in d["structs"]:
            self.emit_struct(body, struct)
        for imported in self.imports:
            body.append("// ---- The types of %s" % imported["library"])
            body.append("")
            self.emit_imported(body, imported)
        if d["callbacks"]:
            body.append("// ---- Callbacks")
            body.append("")
        for callback in d["callbacks"]:
            self.emit_callback(body, callback)
        for entry in d["classes"]:
            body.append("// ---- %s" % entry["name"])
            body.append("")
            if entry["kind"] == "value" and entry.get("record"):
                self.emit_record(body, entry)
            elif entry["kind"] == "value":
                self.emit_value(body, entry)
            elif entry["kind"] == "part":
                self.emit_part(body, entry)
            elif entry["kind"] == "borrowed":
                self.emit_borrowed(body, entry)
            else:
                self.emit_object(body, entry)
                if entry["name"] in self.made:
                    self.emit_protocol(body, self.made[entry["name"]])
        for namespace in d["namespaces"]:
            body.append("// ---- %s" % namespace["name"])
            body.append("")
            self.emit_namespace(body, namespace)
        if d["functions"] or d["constants"]:
            body.append("// ---- Functions")
            body.append("")
        for constant in d["constants"]:
            self.constant(body, "", constant, self.local_name(constant["cName"], self.abi["prefix"], constant["name"]), constant["name"])
            body.append("")
        for operation in d["functions"]:
            self.emit_function(body, operation)

        out = []
        out.append("// The Rust module of %s: every type and call of the library, each made through the C ABI" % d["library"])
        out.append("// (%s). Written by bindings/rust/generate.py from the description of the API; not edited by" % self.abi["header"])
        out.append("// hand. The runtime it stands on (runtime.rs) and the root of the crate are the sources next to it.")
        out.append("")
        out.append("#![allow(dead_code, unused_imports, non_camel_case_types, non_snake_case, non_upper_case_globals, deprecated)]")
        out.append("#![allow(clippy::all)]")
        out.append("")
        out.append("use crate::runtime;")
        out.append("use core::ffi::{c_char, c_void};")
        out.append("use core::ptr::NonNull;")
        out.append("")
        out.append("/// The description of the API these sources were written from: a library made from another")
        out.append("/// answers with another signature.")
        out.append("pub(crate) const ABI_VERSION: u32 = %d;" % self.abi["version"])
        out.append("pub(crate) const API_SIGNATURE: &str = \"%s\";" % self.abi["signature"])
        out.append("")
        out.extend(body)
        out.append("// ---- The C ABI")
        out.append("")
        self.emit_sys(out)
        while out and out[-1] == "":
            out.pop()
        return "\n".join(out) + "\n"

    def runtime(self):
        """The runtime of the generated source under the names of this library."""
        functions = self.runtime_names["functions"]
        words = {
            "LIBRARY": self.library,
            "STRING": self.runtime_names["string"]["cName"],
            "ERROR": self.runtime_names["error"]["cName"],
            "ABI_VERSION": functions["abiVersion"]["cName"],
            "API_SIGNATURE": functions["apiSignature"]["cName"],
            "ERROR_TAKE": functions["errorTake"]["cName"],
            "STRING_CREATE": functions["stringCreate"]["cName"],
            "STRING_RELEASE": functions["stringRelease"]["cName"],
            "LIST_RELEASE": functions["listRelease"]["cName"],
        }
        with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "runtime.rs.in"), encoding="utf-8") as file:
            written = file.read()
        for word, value in words.items():
            written = written.replace("@%s@" % word, value)
        return written


def main():
    parser = argparse.ArgumentParser(description="Writes the Rust source of a library from the description of its API.")
    parser.add_argument("--description", required=True, help="the description of the API (.api.json)")
    parser.add_argument("--output", required=True, help="the Rust source to write (generated.rs)")
    parser.add_argument("--runtime", help="the runtime of the generated source to write (runtime.rs)")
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
