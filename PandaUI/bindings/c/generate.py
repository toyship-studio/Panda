#!/usr/bin/env python3
"""Writes the C ABI of a library from the description of its API: the header and the adapter.

    generate.py --description PandaUI.api.json --header <dir>/CPandaUI/CPandaUI.h
                --source <dir>/CPandaUI.cpp --runtime <dir> [--modulemap <dir>/CPandaUI/module.modulemap]
                [--protocols <dir>/CPandaUIProtocols.hpp]

The header declares what a caller in another language uses: the types and one function per
operation of the description. The source is the adapter: the same functions written in C++ over
the library, with the checks of what a caller passes and the catch no exception gets through. The
runtime (<Module>Runtime.hpp and .cpp, written into the folder given) is what the adapter is made
of — the error of a thread, the strings, the references — under the names of this library, so
the adapters of two libraries are linked into one program. The module map lets a compiler that
reads C through Clang modules (Swift) import the header by name. The header of the protocols
declares, for the C++ code of the library, the objects made from the tables of the C ABI.

Reads the description only (bindings/api/extract.py writes it); the same description gives the
same files. Only the Python standard library is needed.
"""

import argparse
import json
import os
import struct
import sys
import textwrap

# The type each kind of number has in C and in C++.
NUMBERS = {
    "bool": "bool",
    "int8": "int8_t",
    "uint8": "uint8_t",
    "int16": "int16_t",
    "uint16": "uint16_t",
    "int32": "int32_t",
    "uint32": "uint32_t",
    "int64": "int64_t",
    "uint64": "uint64_t",
    "usize": "size_t",
    "float32": "float",
    "float64": "double",
}

SUPPORTED_FORMAT = 5


def stop(message):
    sys.exit("bindings/c/generate.py: " + message)


def comment(text, indent=""):
    """A comment of the library as the lines of a C comment."""
    return ["%s// %s" % (indent, line) if line else "%s//" % indent for line in text.split("\n")] if text else []


def wrapped(text, first, rest):
    """A text of the generator as the lines of a comment, where the names in it are as long as the
    library made them: broken here, not where it is written."""
    return textwrap.wrap(text, 100, initial_indent=first, subsequent_indent=rest, break_long_words=False, break_on_hyphens=False)


def number(value, kind):
    """A default that is a number, as a caller writes it: a float in the fewest digits that are
    the same float."""
    if kind not in ("float32", "float64"):
        return "%d" % value
    form = "f" if kind == "float32" else "d"
    same = struct.unpack(form, struct.pack(form, value))[0]
    if kind == "float32" and same == struct.unpack("f", struct.pack("f", 3.40282347e+38))[0]:
        return "FLT_MAX"
    for digits in range(1, 18):
        written = "%.*g" % (digits, value)
        if struct.unpack(form, struct.pack(form, float(written)))[0] == same:
            return written
    return repr(value)


def split_arguments(text):
    """The parameters of a function as they are written, split at the commas of the top level."""
    parts, depth, start = [], 0, 0
    for index, char in enumerate(text):
        if char in "<(":
            depth += 1
        elif char in ">)":
            depth -= 1
        elif char == "," and depth == 0:
            parts.append(text[start:index].strip())
            start = index + 1
    last = text[start:].strip()
    if last:
        parts.append(last)
    return parts


def literal(value, kind):
    """A value of an enum as C writes a number of its type."""
    suffix = ""
    if kind.startswith("uint"):
        suffix = "u"
    if kind.endswith("64"):
        suffix += "ll"
    return "%d%s" % (value, suffix)


class Generator:
    def __init__(self, described):
        if described.get("format") != SUPPORTED_FORMAT:
            stop("the description has the format %r, this generator reads the format %d" % (described.get("format"), SUPPORTED_FORMAT))
        self.d = described
        self.abi = described["abi"]
        self.prefix = self.abi["prefix"]
        self.macro = self.prefix.upper()
        self.api = self.macro + "_C_API"
        self.ns = self.abi["module"]  # the namespace of the adapter and of its runtime
        self.enums = {enum["name"]: enum for enum in described["enums"]}
        self.structs = {struct["name"]: struct for struct in described["structs"]}
        # The types of other libraries: the header of each declares them, the adapter converts
        # them as it does its own.
        self.imports = described.get("imports", [])
        self.imported_enums = [enum for imported in self.imports for enum in imported["enums"]]
        self.imported_structs = [struct for imported in self.imports for struct in imported["structs"]]
        self.enums.update({enum["name"]: enum for enum in self.imported_enums})
        self.structs.update({struct["name"]: struct for struct in self.imported_structs})
        self.handles = {handle["name"]: handle for handle in described["handles"]}
        self.lists = {listed["name"]: listed for listed in described["lists"]}
        self.classes = {entry["name"]: entry for entry in described["classes"]}
        self.callbacks = {callback["cName"]: callback for callback in described["callbacks"]}
        self.runtime = described["runtime"]
        self.error = self.runtime["error"]
        self.codes = {code["name"]: code["cName"] for code in self.error["codes"]}
        # The classes a caller derives from, each by its name: an object of one, or of a class
        # derived from it, may be made for a peer — an object of the caller that owns it.
        self.made = {protocol["class"]: protocol for protocol in described["protocols"] if "class" in protocol}
        # And the ones that are the table alone, whose objects the C++ code of the library makes.
        self.tables = [protocol for protocol in described["protocols"] if "class" not in protocol]
        for name, protocol in self.made.items():
            if self.classes[name]["base"]:
                stop("%s: a class a caller derives from is the first of its hierarchy here" % name)

    # ---------------------------------------------------------------- what the description says

    def told(self, operation):
        """The comment of a function: what the library says of it, its thread — every function
        belongs to the main thread unless it says otherwise — and the defaults of its
        parameters, which a caller in C writes out."""
        lines = comment(operation["doc"])
        if operation.get("thread") == "any":
            lines.append("// May be called on any thread.")
        defaults = []
        for parameter in operation.get("parameters", []):
            default = parameter.get("default")
            # A place of the caller (`Error *error = nullptr`) is always given in C.
            if not default or default["kind"] == "expression" or parameter.get("access"):
                continue
            described = parameter["type"]
            if default["kind"] == "number":
                value = number(default["value"], described["kind"])
            elif default["kind"] == "bool":
                value = "true" if default["value"] else "false"
            elif default["kind"] == "case":
                cases = {case["name"]: case["cName"] for case in self.enums[described["name"]]["cases"]}
                value = cases[default["name"]]
            elif described["kind"] == "callback":
                value = "none"
            elif described["kind"] == "handle":
                value = "0"
            elif described["kind"] == "string":
                value = "an empty one"
            elif described["kind"] == "struct" and self.structs[described["name"]].get("default"):
                value = "%s()" % self.structs[described["name"]]["default"]
            else:
                # A value of the library: the one its constructor without arguments makes.
                made = [
                    constructor["cName"]
                    for constructor in self.classes.get(described.get("class"), {}).get("constructors", [])
                    if not constructor["parameters"]
                ]
                value = "%s()" % made[0] if made else "the default of its type"
            defaults.append("%s %s" % (self.c_parameter_name(operation, parameter), value))
        if defaults:
            text = "The defaults: " + ", ".join(defaults) + "."
            words, line = text.split(" "), ""
            for word in words:
                if line and len(line) + 1 + len(word) > 96:
                    lines.append("// " + line)
                    line = word
                else:
                    line = (line + " " + word) if line else word
            lines.append("// " + line)
        return lines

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

    def field_type(self, described, where):
        """The type of a field of a structure, or of an item of a list a call returns."""
        kind = described["kind"]
        if kind in NUMBERS:
            return NUMBERS[kind]
        if kind == "token":
            return "void *"
        if kind == "enum":
            return self.enums[described["name"]]["cName"]
        if kind == "struct":
            return self.structs[described["name"]]["cName"]
        if kind == "handle":
            return self.handles[described["name"]]["cName"]
        if kind == "string":
            return self.runtime["string"]["cName"]
        if kind in ("object", "value"):
            return self.classes[described["class"]]["cName"] + " *"
        stop("%s: a field of the kind '%s' has no form in C here" % (where, kind))

    def cpp_type(self, described, where):
        """The type a value of the description has in the library, where the adapter names it:
        an item of a list, what a callback is called with and what it returns."""
        kind = described["kind"]
        if kind == "void":
            return "void"
        if kind in NUMBERS:
            return NUMBERS[kind]
        if kind == "token":
            return "void *"
        if kind == "string":
            return "std::string"
        if kind == "enum":
            return self.enums[described["name"]]["cpp"]
        if kind == "struct":
            return self.structs[described["name"]]["cpp"]
        if kind == "handle":
            return self.handles[described["name"]]["cpp"]
        if kind == "object":
            cpp = self.classes[described["class"]]["cpp"]
            return {"shared": "std::shared_ptr<%s>", "pointer": "%s *", "reference": "%s &"}[described["cpp"]] % cpp
        if kind in ("value", "borrowed"):
            return self.classes[described["class"]]["cpp"]
        if kind == "list":
            return "std::vector<%s>" % (described.get("cpp") or self.cpp_type(described["of"], where))
        stop("%s: a value of the kind '%s' has no type the adapter names" % (where, kind))

    def owners(self, entry):
        """A part with what it is reached through: (the class a caller holds, the accessors from
        it to the part, in their order)."""
        accessors = []
        while entry["kind"] == "part":
            accessors.insert(0, entry["accessor"])
            entry = self.classes[entry["owner"]]
        return entry, accessors

    def signature(self, name, c):
        parameters = ", ".join(self.declare(p["type"], p["name"]) for p in c["parameters"]) or "void"
        return "%s(%s)" % (self.declare(c["returns"], name), parameters)

    @staticmethod
    def declare(type_text, name):
        """`PUView *` + `self` -> `PUView *self`."""
        return type_text + name if type_text.endswith("*") else "%s %s" % (type_text, name)

    def operations(self, entry):
        """Every operation of a class or of a structure with the kind of its call."""
        for operation in entry["constructors"]:
            yield operation, "constructor"
        for found in entry["properties"]:
            for accessor in (found["getter"], found["setter"]):
                if accessor:
                    yield accessor, "static" if accessor["static"] else "method"
        for operation in entry["methods"]:
            yield operation, "static" if operation["static"] else "method"

    def all_operations(self):
        for entry in self.d["structs"] + self.d["classes"]:
            for operation, _ in self.operations(entry):
                yield operation
        for namespace in self.d["namespaces"]:
            yield from namespace["functions"]
        yield from self.d["functions"]

    # ---------------------------------------------------------------- the header

    def header(self):
        d, prefix, macro, api = self.d, self.prefix, self.macro, self.api
        string, error = self.runtime["string"]["cName"], self.error["cName"]
        functions = self.runtime["functions"]
        guard = "%s_H" % self.abi["module"].upper()
        objects = [entry for entry in d["classes"] if entry["kind"] == "object"]
        values = [entry for entry in d["classes"] if entry["kind"] == "value"]
        borrowed = [entry for entry in d["classes"] if entry["kind"] == "borrowed"]
        parts = [entry for entry in d["classes"] if entry["kind"] == "part"]
        an_object = objects[0] if objects else None
        operations = list(self.all_operations()) + [f for n in d["namespaces"] for f in n["functions"]] + d["functions"]
        out = []
        add = out.append

        add("// The C ABI of %s: what a caller in another language is compiled against. Written by" % d["library"])
        add("// bindings/c/generate.py from the description of the API (%s.api.json); not edited by hand." % d["library"])
        add("//")
        add("// The conventions — %s_ABI_VERSION counts them, not the functions:" % macro)
        add("//")
        if an_object:
            root = self.root(an_object["name"])
            derived = [entry for entry in objects if entry["base"]]
            add("// - An object of the library is held through a reference (%s *): one owner of the object." % root["cName"])
            add("//   A reference a function returns belongs to the caller, who releases it once")
            add("//   (%s). A reference passed to a function, or to a callback, is lent for the" % root["lifetime"]["release"])
            add("//   call: what keeps the object takes a reference of its own (%s). The object" % root["lifetime"]["retain"])
            add("//   lives while anything holds it — a reference, the view it is in, the window.")
            if derived:
                first = derived[0]
                base = self.classes[first["base"]]
                add("//   A reference to a class is a reference to its base classes (%s_%s_as_%s, or" % (prefix, self.word(first), self.word(base)))
                add("//   %s_as_%s for a reference to any class derived from the base — C only);" % (prefix, self.word(base)))
                add("//   passed as a class the object is not, it is an error of the call. Whether the object")
                add("//   of a reference is of a class is asked (%s): the same reference as one to" % first["cast"]["cName"])
                add("//   the class, or null.")
        if values:
            add("// - A value of the library (%s *) is a copy the caller owns: released once by the" % values[0]["cName"])
            add("//   release function of its type, passed to a function it stays the caller's. One with")
            add("//   fields has a function that reads each and one that writes it; a pointer to non-const")
            add("//   is the value the function writes (a parameter, what a callback is given to fill).")
            add("//   Where a value may be absent, null is none.")
        if borrowed:
            add("// - An object the library owns (%s *) is lent, not held: there is nothing to release," % borrowed[0]["cName"])
            add("//   and the address is good while its owner lives — a call with one that is gone fails.")
        if parts:
            part = parts[0]
            add("// - A part of an object (%s of %s) has no reference of its own: its functions take" % (part["name"], self.owners(part)[0]["name"]))
            add("//   the object.")
        if d["handles"]:
            add("// - A handle (%s) is the number of something the library holds; 0 names nothing." % d["handles"][0]["cName"])
        if '"kind": "token"' in json.dumps(d):
            add("// - A token (void *) is an address the library keeps for its caller and never looks behind:")
            add("//   what it names, and how long that lives, is the caller's.")
        add("// - A string goes in as UTF-8 bytes with their count, no terminating zero needed, and comes")
        add("//   out as a %s the caller releases (%s)." % (string, functions["stringRelease"]["cName"]))
        if d["lists"]:
            add("// - A list goes in as the address of its items and their count. It comes out as a structure")
            add("//   of both (%s) whose items the caller releases, all at once (%s); a" % (d["lists"][0]["cName"], functions["listRelease"]["cName"]))
            add("//   list without items has none to release. The strings of a list are a part of its items.")
            add("//   A reference or a value in a list a call returned is the caller's, each released as one.")
        if any(parameter.get("access") == "inout" for operation in operations for parameter in operation["parameters"]):
            add("// - A parameter that is a pointer to a number, a handle, a token or a structure is a place of")
            add("//   the caller: the function reads it and writes it. It is never null.")
        if d["callbacks"]:
            add("// - A callback is a function with a context. One the library keeps has `release`: called once")
            add("//   when the library lets the callback go — replaced, removed, or with the object that held")
            add("//   it, whether `invoke` was ever called or not, and also when the call that passed it failed.")
            add("//   A callback without `release` is called before the function returns, or not at all. A")
            add("//   callback whose `invoke` is null is no callback. What a callback is given is lent for")
            add("//   the call. A string it returns is made by %s, and a reference it" % functions["stringCreate"]["cName"])
            add("//   returns is one of its own: the library releases both.")
        made = [protocol for protocol in d["protocols"] if "class" in protocol]
        if made:
            protocol = made[0]
            based = [method for method in protocol["methods"] if "base" in method]
            out.extend(wrapped(
                "A class a caller derives from is a table of functions (%s): its methods. An object made with one (%s%s) "
                "calls a method with the `self` it was made with%s. A method the table leaves null is the one of the "
                "class itself%s. What a method is given is lent for the call; a string or a reference it returns is one "
                "of its own, as of a callback." % (
                    protocol["cName"], protocol["create"],
                    "; for a class derived from it, %s" % protocol["begin"] if "begin" in protocol else "",
                    " and with itself: the object owns `self`, which keeps no reference to the object" if protocol.get("object") else "",
                    ", which a method of the table calls for the rest of its work (%s)" % based[0]["base"]["cName"] if based else ""),
                "// - ", "//   "))
            if "peer" in protocol:
                out.extend(wrapped(
                    "An object of the caller may own an object of such a class: its peer (%s, %s) — an object of a "
                    "language whose objects are counted, of a class derived from a class of the library. The reference "
                    "such an object is made with is a part of it, not one to release. Whatever of the library holds the "
                    "object holds the peer instead, and the peer lets the object go when nothing holds the peer (%s)." % (
                        protocol["peer"]["begin"], protocol["peer"]["attach"], protocol["peer"]["destroy"]),
                    "// - ", "//   "))
        if any("default" in parameter for operation in operations for parameter in operation.get("parameters", [])):
            add("// - Every argument is written: C has no defaults. Where the library has one for a parameter")
            add("//   the comment of the function names it (\"The defaults: spacing 0.\") — what the bindings")
            add("//   of the other languages pass for an argument that is left out.")
        add("// - A call that fails does nothing more and returns zero: no object, an empty string, a zeroed")
        add("//   structure. The first failure of a thread is kept until %s reads it." % functions["errorTake"]["cName"])
        add("//   No exception of the library leaves a function.")
        add("// - Everything is called on one thread: the one that runs the interface and the game.")
        add("")
        add("#ifndef %s" % guard)
        add("#define %s" % guard)
        add("")
        add("#include <stdbool.h>")
        add("#include <stddef.h>")
        add("#include <stdint.h>")
        for imported in self.imports:
            add("")
            add("// The types of %s this API is written with." % imported["library"])
            add("#include <%s>" % imported["header"])
        add("")
        add("#if defined(_WIN32) && defined(%s_SHARED)" % self.abi["module"].upper())
        add("#    ifdef %s_BUILD" % self.abi["module"].upper())
        add("#        define %s __declspec(dllexport)" % api)
        add("#    else")
        add("#        define %s __declspec(dllimport)" % api)
        add("#    endif")
        add("#elif defined(__GNUC__)")
        add("#    define %s __attribute__((visibility(\"default\")))" % api)
        add("#else")
        add("#    define %s" % api)
        add("#endif")
        add("")
        add("#ifdef __cplusplus")
        add("extern \"C\" {")
        add("#endif")
        add("")
        add("// The conventions above, and everything a caller is compiled against: the functions with")
        add("// their signatures, the structures, the values of the enums. A library answers with its own")
        add("// (%s, %s): bindings made from another description differ in the second." % (functions["abiVersion"]["cName"], functions["apiSignature"]["cName"]))
        add("#define %s_ABI_VERSION %d" % (macro, self.abi["version"]))
        add("#define %s_API_SIGNATURE \"%s\"" % (macro, self.abi["signature"]))
        add("%s %s;" % (api, self.signature(functions["abiVersion"]["cName"], functions["abiVersion"]["c"])))
        add("%s %s;" % (api, self.signature(functions["apiSignature"]["cName"], functions["apiSignature"]["c"])))
        add("")
        add("// A string a call returns: `length` bytes of UTF-8 and a zero after them. `bytes` is null only")
        add("// when the call failed. In a list a caller passes it is the bytes and their count alone.")
        add("typedef struct %s {" % string)
        add("    const char *bytes;")
        add("    size_t length;")
        add("} %s;" % string)
        add("%s %s;" % (api, self.signature(functions["stringRelease"]["cName"], functions["stringRelease"]["c"])))
        add("// A string for the library to release: what a callback returns. The bytes are copied.")
        add("%s %s;" % (api, self.signature(functions["stringCreate"]["cName"], functions["stringCreate"]["c"])))
        add("")
        add("// The items of a list a call returned are no more. Null is nothing to release.")
        add("%s %s;" % (api, self.signature(functions["listRelease"]["cName"], functions["listRelease"]["c"])))
        add("")
        add("// Why a call did not do its work.")
        add("typedef int32_t %s;" % error)
        for code in self.error["codes"]:
            out.extend(comment(code["doc"]))
            add("#define %s ((%s)%d)" % (code["cName"], error, code["value"]))
        add("// The first error of this thread since the last call of this function, and no error from now")
        add("// on. `message`, unless null, is given what went wrong in words: a string to release.")
        add("%s %s;" % (api, self.signature(functions["errorTake"]["cName"], functions["errorTake"]["c"])))

        if d["enums"]:
            add("")
            add("/* ------------------------------ Enums ------------------------------ */")
        for enum in d["enums"]:
            add("")
            out.extend(comment(enum["doc"]))
            if enum["flags"]:
                add("// A set: its values are joined with |.")
            if enum["open"]:
                add("// Open: a number that is none of these is a value too.")
            add("typedef %s %s;" % (NUMBERS[enum["underlying"]], enum["cName"]))
            for case in enum["cases"]:
                text = "#define %s ((%s)%s)" % (case["cName"], enum["cName"], literal(case["value"], enum["underlying"]))
                add(text + (" // " + " ".join(case["doc"].split()) if case["doc"] else ""))

        if d["handles"]:
            add("")
            add("/* ------------------------------ Handles ------------------------------ */")
        for handle in d["handles"]:
            add("")
            out.extend(comment(handle["doc"]))
            add("typedef %s %s;" % (NUMBERS[handle["underlying"]], handle["cName"]))
            for constant in handle["constants"]:
                out.extend(comment(constant["doc"]))
                add("#define %s \"%s\"" % (constant["cName"], constant["value"]))

        referenced = [entry for entry in d["classes"] if entry["kind"] != "part"]
        if referenced:
            add("")
            add("/* ------------------------------ References ------------------------------ */")
            add("")
        for entry in referenced:
            add("typedef struct %s %s;" % (entry["cName"], entry["cName"]))

        if d["structs"]:
            add("")
            add("/* ------------------------------ Structures ------------------------------ */")
        for struct in d["structs"]:
            add("")
            out.extend(comment(struct["doc"]))
            add("typedef struct %s {" % struct["cName"])
            for field in struct["fields"]:
                out.extend(comment(field["doc"], "    "))
                where = struct["name"] + "." + field["name"]
                if field["type"]["kind"] == "array":
                    add("    %s %s[%d];" % (self.field_type(field["type"]["of"], where), field["name"], field["type"]["count"]))
                else:
                    add("    %s;" % self.declare(self.field_type(field["type"], where), field["name"]))
            add("} %s;" % struct["cName"])
            add("// A %s as the library makes it when nothing is said." % struct["cName"])
            add("%s %s %s(void);" % (api, struct["cName"], struct["default"]))

        if d["lists"]:
            add("")
            add("/* ------------------------------ Lists ------------------------------ */")
        for listed in d["lists"]:
            add("")
            add("typedef struct %s {" % listed["cName"])
            item = self.field_type(listed["of"], listed["name"])
            add("    %s;" % self.declare(item + "*" if item.endswith("*") else item + " *", "items"))
            add("    size_t count;")
            add("} %s;" % listed["cName"])

        if d["callbacks"]:
            add("")
            add("/* ------------------------------ Callbacks ------------------------------ */")
        for callback in d["callbacks"]:
            add("")
            if callback.get("thread") == "worker":
                add("// Kept by the library, which calls `invoke` on a worker thread of its own, not on the main")
                add("// thread: what `context` holds is used there. `release` is called once, on either thread.")
            elif callback["lifetime"] == "retained":
                add("// Kept by the library: `release` is called once when it lets the callback go.")
            else:
                add("// Called before the function it is passed to returns, or not at all.")
            add("typedef struct %s {" % callback["cName"])
            add("    void *context;")
            parameters = ", ".join(self.declare(p["type"], p["name"]) for p in callback["c"]["parameters"])
            add("    %s;" % self.declare(callback["c"]["returns"], "(*invoke)(%s)" % parameters))
            if callback["lifetime"] == "retained":
                add("    void (*release)(void *context);")
            add("} %s;" % callback["cName"])

        if d["protocols"]:
            add("")
            add("/* ------------------------------ Protocols ------------------------------ */")
        for protocol in d["protocols"]:
            add("")
            out.extend(comment(protocol["doc"]))
            if protocol["doc"]:
                add("//")
            if "class" in protocol:
                out.extend(wrapped(
                    "A %s written in another language is this table: the library calls a method with the `self` the "
                    "object was made with%s (%s). A method that is null is the one of %s itself." % (
                        protocol["name"], " and with the %s" % protocol["name"] if protocol.get("object") else "",
                        protocol["create"], protocol["name"]),
                    "// ", "// "))
            else:
                add("// A %s written in another language is this table: the library calls a method with the" % protocol["name"])
                add("// `self` the object was made with. A method that is null is not called.")
            add("typedef struct %s {" % protocol["cName"])
            of = protocol.get("class")  # the class the methods written now are of
            for method in protocol["methods"]:
                if method.get("class") != of:
                    of = method["class"]
                    add("")
                    out.extend(wrapped(
                        "What a %s has over a %s: called for an object of a class derived from %s alone, and given "
                        "as one." % (of, protocol["name"], of), "    // ", "    // "))
                out.extend(comment(method["doc"], "    "))
                if method.get("pure"):
                    add("    // Has to be there: %s has no such method of its own." % protocol["name"])
                parameters = ", ".join(self.declare(p["type"], p["name"]) for p in method["c"]["parameters"])
                add("    %s;" % self.declare(method["c"]["returns"], "(*%s)(%s)" % (method["cName"], parameters)))
            add("} %s;" % protocol["cName"])

        def constants(entry):
            # A constant of the library is read by a function: the library says its value.
            for constant in entry["constants"]:
                out.extend(comment(constant["doc"]))
                add("%s %s;" % (api, self.signature(constant["cName"], constant["c"])))

        for struct in d["structs"]:
            declared = list(self.operations(struct))
            if not declared and not struct["constants"]:
                continue
            add("")
            add("/* ------------------------------ %s ------------------------------ */" % struct["name"])
            add("")
            constants(struct)
            for operation, _ in declared:
                out.extend(self.told(operation))
                add("%s %s;" % (api, self.signature(operation["cName"], operation["c"])))

        for entry in d["classes"]:
            add("")
            title = entry["name"] + (" : " + entry["base"] if entry["base"] else "")
            add("/* ------------------------------ %s ------------------------------ */" % title)
            add("")
            out.extend(comment(entry["doc"]))
            lifetime = entry.get("lifetime", {})
            c_name = entry["cName"]
            if entry["kind"] == "object" and lifetime:
                add("// One more reference to the object, for the caller.")
                add("%s %s *%s(const %s *self);" % (api, c_name, lifetime["retain"], c_name))
                add("// The reference is no more; the object goes with its last owner. Null is nothing to release.")
                add("%s void %s(%s *self);" % (api, lifetime["release"], c_name))
                add("// The name of the class of the object, the nearest one this header has: \"%s\" for one that" % entry["name"])
                add("// is of none of the classes derived from it. A string of the library, not to release.")
                add("%s const char *%s(const %s *self);" % (api, lifetime["className"], c_name))
                add("// The same number for every reference to the same object, while the object lives.")
                add("%s uint64_t %s(const %s *self);" % (api, lifetime["identity"], c_name))
            elif entry["kind"] == "value" and entry.get("unique"):
                add("// A value of one owner: made, used where it is and let go. There is no copy of it. Null is")
                add("// nothing to release.")
                add("%s void %s(%s *self);" % (api, lifetime["release"], c_name))
            elif entry["kind"] == "value":
                add("// One more copy of the value, for the caller.")
                add("%s %s *%s(const %s *self);" % (api, c_name, lifetime["copy"], c_name))
                add("// The copy is no more. Null is nothing to release.")
                add("%s void %s(%s *self);" % (api, lifetime["release"], c_name))
            elif entry["kind"] == "borrowed":
                add("// Lent by the library: not released, and good while its owner lives.")
            elif entry["kind"] == "part":
                owner, accessors = self.owners(entry)
                add("// A part of a %s (%s): its functions take the %s." % (owner["name"], "().".join(accessors) + "()", owner["name"]))
            for ancestor in self.ancestors(entry["name"]) if entry["kind"] == "object" else []:
                name = "%s_%s_as_%s" % (prefix, self.word(entry), self.word(ancestor))
                add("static inline %s *%s(%s *self) {" % (ancestor["cName"], name, c_name))
                add("    return (%s *)self;" % ancestor["cName"])
                add("}")
            if "cast" in entry:
                cast, root = entry["cast"], self.classes[entry["cast"]["from"]]
                out.extend(wrapped(
                    "A reference to a %s as one to a %s when the object is a %s — the same reference, not one more — and "
                    "null when it is not: no error of the call." % (root["name"], entry["name"], entry["name"]), "// ", "// "))
                add("%s %s *%s(%s *self);" % (api, c_name, cast["cName"], root["cName"]))
            constants(entry)
            for operation, _ in self.operations(entry):
                out.extend(self.told(operation))
                add("%s %s;" % (api, self.signature(operation["cName"], operation["c"])))
            for protocol in d["protocols"]:
                if protocol.get("class") != entry["name"]:
                    continue
                name = entry["name"]
                out.extend(wrapped(
                    "A %s of one's own: its methods are the functions of the table, each called with `self`%s. The table is "
                    "copied. `release`, unless null, is called once with `self` when the %s is no more — and at once when it "
                    "could not be made. A reference for the caller." % (
                        name, " and with the %s" % name if protocol.get("object") else "", name),
                    "// ", "// "))
                add("%s %s;" % (api, self.made_signature(protocol, entry)))
                add("// The `self` the methods of a %s of one's own are called with; null for any other %s." % (name, name))
                add("%s void *%s(const %s *self);" % (api, protocol["self"], c_name))
                made = [operation["cName"] for other in d["classes"] if other["kind"] == "object" and self.root(other["name"]) is entry
                        for operation in other["constructors"]]
                made = ", ".join(made[:2]) + (", ..." if len(made) > 2 else "")
                if "begin" in protocol:
                    out.extend(wrapped(
                        "The next %s, or object of a class derived from it, that this thread makes (%s; not %s) is one's own: "
                        "a button or a label with the methods of the table over the ones of its class. `methods`, `self` and "
                        "`release` are as there; the reference it is made with is released as any other." % (
                            name, made, protocol["create"]),
                        "// ", "// "))
                    add("%s %s;" % (api, self.begin_signature(protocol)))
                if "peer" in protocol:
                    peer = protocol["peer"]
                    out.extend(wrapped(
                        "The next %s, or object of a class derived from it, that this thread makes (%s; not %s) is made "
                        "for a peer: an object of the caller that owns it — of a language whose objects are counted, of a "
                        "class derived from the class of the library. The reference it is made with is then a part of the "
                        "object: not released, and good until %s." % (
                            name, made, protocol["create"], peer["destroy"]),
                        "// ", "// "))
                    add("%s void %s(void);" % (api, peer["begin"]))
                    out.extend(wrapped(
                        "Names the peer of a %s made for one. `methods`, unless null, is the table of its methods, each "
                        "called with `peer` as `self`; it is not copied, and outlives the object. Whatever of the library "
                        "holds the object — the %s it is in, a callback — holds the peer instead: `retain` is called when "
                        "the first of them takes the object, `release` when the last lets it go. A weak reference of the "
                        "library to the object lasts as long as they do." % (name, protocol.get("object", "object")),
                        "// ", "// "))
                    add("%s %s;" % (api, self.peer_signature(protocol, entry)))
                    add("// The peer of a %s that has one; null for any other %s." % (name, name))
                    add("%s void *%s(const %s *self);" % (api, peer["object"], c_name))
                    out.extend(wrapped(
                        "The %s of a peer is no more: called by the peer when nothing holds it any more, with the reference "
                        "its %s was made with." % (name, name), "// ", "// "))
                    add("%s void %s(%s *self);" % (api, peer["destroy"], c_name))
            for method in self.methods_of(entry):
                if "base" in method:
                    out.extend(self.told(method["base"]))
                    add("%s %s;" % (api, self.signature(method["base"]["cName"], method["base"]["c"])))

        # The base classes, each with the classes derived from it: its own first.
        derived = {}
        for entry in d["classes"]:
            for ancestor in self.ancestors(entry["name"]) if entry["kind"] == "object" else []:
                derived.setdefault(ancestor["name"], [ancestor]).append(entry)
        if derived:
            add("")
            add("/* ------------------------------ A reference as one to a base class ------------------------------ */")
            add("")
            first = next(iter(derived.values()))
            add("// A reference to an object as one to a base class of its class, whatever that class is:")
            add("// %s_as_%s(object) is %s_%s_as_%s(object) for a %s. In C alone (C11);" % (
                prefix, self.word(first[0]), prefix, self.word(first[1]), self.word(first[0]), first[1]["name"]))
            add("// a reference to an object of a class that is not derived from the base does not compile.")
            add("#ifndef __cplusplus")
            for entries in derived.values():
                base, word = entries[0], self.word(entries[0])
                add("static inline %s *%s_%s_as_%s(%s *self) {" % (base["cName"], prefix, word, word, base["cName"]))
                add("    return self;")
                add("}")
                add("#    define %s_as_%s(object) \\" % (prefix, word))
                add("        _Generic((object), \\")
                for index, entry in enumerate(entries):
                    last = index == len(entries) - 1
                    add("            %s *: %s_%s_as_%s%s \\" % (entry["cName"], prefix, self.word(entry), word, "" if last else ","))
                add("        )(object)")
            add("#endif")

        for namespace in d["namespaces"]:
            add("")
            add("/* ------------------------------ %s ------------------------------ */" % namespace["name"])
            add("")
            out.extend(comment(namespace["doc"]))
            constants(namespace)
            for operation in namespace["functions"]:
                out.extend(self.told(operation))
                add("%s %s;" % (api, self.signature(operation["cName"], operation["c"])))

        if d["functions"] or d["constants"]:
            add("")
            add("/* ------------------------------ Functions ------------------------------ */")
            add("")
        constants(d)
        for operation in d["functions"]:
            out.extend(self.told(operation))
            add("%s %s;" % (api, self.signature(operation["cName"], operation["c"])))

        add("")
        add("#ifdef __cplusplus")
        add("}")
        add("#endif")
        add("")
        add("#endif")
        return "\n".join(out) + "\n"

    def word(self, entry):
        """The class in the names of its functions: `stack_view` of pandaui_stack_view_create."""
        return entry["cPrefix"][len(self.prefix) + 1 :]

    # ---------------------------------------------------------------- the adapter

    def from_c(self, described, expression, where, name=None):
        """The expression that makes the argument of the library from what the caller passed:
        `expression` is the value in C, `name` what the parameter is called in a message."""
        kind, ns = described["kind"], self.ns
        name = name or expression
        if described.get("optional"):
            present = dict(described)
            del present["optional"]
            return "%s != nullptr ? std::optional<%s>(%s) : std::nullopt" % (
                expression, self.cpp_type(present, where), self.from_c(present, "(*%s)" % expression, where, name))
        if kind in NUMBERS or kind == "token":
            return expression
        if kind == "string":
            made = "%s::text(%s, %s_length, \"%s\")" % (ns, expression, expression, name)
            if described.get("cpp") == "path":
                return "%s::pathOf(%s)" % (ns, made)
            # A text the library takes as `const char *` ends with a zero: the copy does.
            return made + ".c_str()" if described.get("cpp") == "pointer" else made
        if kind == "enum":
            return "%s::as%s(%s, \"%s\")" % (ns, described["name"].replace(".", ""), expression, name)
        if kind == "struct":
            return "%s::fromC(%s)" % (ns, expression)
        if kind == "handle":
            return self.handles[described["name"]]["make"].format(id=expression)
        if kind == "object":
            entry = self.classes[described["class"]]
            form = {"shared": "shared", "reference": "object", "pointer": "objectIfAny"}.get(described.get("cpp"))
            if not form:
                stop("%s: an object passed as '%s' has no form in the adapter" % (where, described.get("cpp")))
            if form == "shared" and described.get("nullable"):
                form = "sharedIfAny"
            return "%s::%s<%s, %s>(%s, \"%s\", \"%s\")" % (ns, form, entry["cpp"], self.root(entry["name"])["cpp"], expression, name, entry["name"])
        if kind == "value":
            form = "valueIfAny" if described.get("nullable") else "value"
            return "%s::%s<%s>(%s, \"%s\")" % (ns, form, self.classes[described["class"]]["cpp"], expression, name)
        if kind == "borrowed":
            entry = self.classes[described["class"]]
            form = "lentIfAny" if described.get("nullable") else "lent"
            return "%s::%s<%s>(%s, %s::%s(reinterpret_cast<const %s *>(%s)), \"%s\", \"%s\")" % (
                ns, form, entry["cpp"], expression, self.d["namespace"], entry["alive"], entry["cpp"], expression, name, entry["name"])
        if kind == "part":
            owner, accessors = self.owners(self.classes[described["class"]])
            reached = self.from_c({"kind": owner["kind"], "class": owner["name"], "cpp": "reference"}, expression, where, name)
            return reached + "".join(".%s()" % accessor for accessor in accessors)
        if kind == "callback":
            return "std::move(%s_)" % expression
        if kind == "list" and described.get("span"):
            return "%s::span<%s>(%s, %s_count, \"%s\")" % (ns, described["cpp"], expression, expression, name)
        if kind == "list":
            item = described["of"]
            made = self.item_from_c(item, where, name)
            return "%s::items<%s>(%s, %s_count, \"%s\", [](const auto &item) { return %s; })" % (
                ns, described.get("cpp") or self.cpp_type(item, where), expression, expression, name, made)
        stop("%s: a parameter of the kind '%s' has no form in the adapter" % (where, kind))

    def item_from_c(self, item, where, name):
        """The expression that makes an item of a list of the library from `item`, one a caller passed."""
        if item["kind"] == "string":
            return "%s::text(item.bytes, item.length, \"%s\")" % (self.ns, name)
        return self.from_c(item, "item", where, name)

    def c_value(self, described, expression, where):
        """The expression that makes a plain value of C — a number, an enum, a handle, a token,
        a structure — from the one of the library."""
        kind = described["kind"]
        if kind in NUMBERS or kind == "token":
            return expression
        if kind == "enum":
            return "static_cast<%s>(%s)" % (self.enums[described["name"]]["cName"], expression)
        if kind == "struct":
            return "%s::toC(%s)" % (self.ns, expression)
        if kind == "handle":
            return self.handles[described["name"]]["read"].format(value=expression)
        stop("%s: a value of the kind '%s' is not a plain value of C" % (where, kind))

    def owned(self, described, expression, where):
        """The expression that makes what the caller owns from now on — a reference to an object,
        a copy of a value — or null where there is none."""
        kind, ns = described["kind"], self.ns
        entry = self.classes[described["class"]]
        if kind == "object":
            form = {"shared": "givenOrNone" if described.get("nullable") else "given", "pointer": "givenIfAny"}.get(described.get("cpp"))
            if not form:
                stop("%s: an object returned as '%s' has no form in the adapter" % (where, described.get("cpp")))
            return "%s::%s<%s, %s>(%s)" % (ns, form, entry["cName"], self.root(entry["name"])["cpp"], expression)
        if kind == "value":
            form = "copiedIfAny" if described.get("nullable") else "copied"
            return "%s::%s<%s, %s>(%s)" % (ns, form, entry["cName"], entry["cpp"], expression)
        stop("%s: a value of the kind '%s' is not owned by its caller" % (where, kind))

    def to_c(self, described, expression, where):
        """The statement that returns what the library gave, in the form of C."""
        kind, ns = described["kind"], self.ns
        if kind == "void":
            return "%s;" % expression
        if described.get("optional"):
            # A std::optional or a pointer of the library: there, it is written into the place
            # of the caller.
            return "if (const auto &found_ = %s; found_) { %s::place(result, \"result\"); *result = %s; return true; } return false;" % (
                expression, ns, self.c_value(described, "(*found_)", where))
        if kind in NUMBERS or kind in ("enum", "struct", "handle", "token"):
            return "return %s;" % self.c_value(described, expression, where)
        if kind == "string" and described.get("cpp") == "path":
            return "return %s::string(%s::pathText(%s));" % (ns, ns, expression)
        if kind == "string":
            return "return %s::string(%s);" % (ns, expression)
        if kind == "list":
            listed, item = self.lists[described["name"]], described["of"]
            if item["kind"] == "string":
                return "return %s::strings<%s>(%s);" % (ns, listed["cName"], expression)
            if item["kind"] in ("object", "value"):
                entry = self.classes[item["class"]]
                drop = "%s::Box<%s>" % (ns, self.root(entry["name"])["cpp"]) if item["kind"] == "object" else entry["cpp"]
                # Where the library has no object to give, the list has no item.
                made = self.owned(dict(item, nullable=True) if item["kind"] == "object" else item, "item", where)
                return "return %s::owned<%s>(%s, [](const auto &item) { return %s; }, [](%s *item) { delete reinterpret_cast<%s *>(item); });" % (
                    ns, listed["cName"], expression, made, entry["cName"], drop)
            return "return %s::list<%s>(%s, [](const auto &item) { return %s; });" % (
                ns, listed["cName"], expression, self.c_value(item, "item", where))
        if kind in ("object", "value"):
            return "return %s;" % self.owned(described, expression, where)
        if kind == "borrowed":
            entry = self.classes[described["class"]]
            address = expression if described.get("nullable") else "&%s" % expression
            return "return reinterpret_cast<%s *>(const_cast<%s *>(%s));" % (entry["cName"], entry["cpp"], address)
        stop("%s: a result of the kind '%s' has no form in the adapter" % (where, kind))

    def function(self, out, c_name, c, body):
        """One function of the C ABI, with the signature of the description."""
        self.guarded(out, c_name, self.signature(c_name, c), body, c["returns"] != "void")

    def guarded(self, out, c_name, signature, body, returns):
        """The body of a function of the C ABI inside the catch no exception gets through."""
        out.append("%s {" % signature)
        out.append("    %s::entered(\"%s\");" % (self.ns, c_name))
        out.append("    try {")
        out.extend("        " + line for line in body)
        out.append("    } catch (...) {")
        out.append("        %s::failed(\"%s\");" % (self.ns, c_name))
        out.append("    }")
        if returns:
            out.append("    return {};")
        out.append("}")
        out.append("")

    def self_lines(self, owner, operation, variable="self_"):
        """What makes the object an operation is called on from the `self` a caller passed: the
        statements, and what is written back to the caller after the call."""
        ns, kind, cpp = self.ns, owner["kind"], owner["cpp"]
        if kind == "object":
            return ["%s &%s = %s::object<%s, %s>(self, \"self\", \"%s\");" % (cpp, variable, ns, cpp, self.root(owner["name"])["cpp"], owner["name"])], []
        if kind == "borrowed":
            return ["%s &%s = %s;" % (cpp, variable, self.from_c({"kind": "borrowed", "class": owner["name"]}, "self", operation["cName"]))], []
        if kind == "part":
            holder, accessors = self.owners(owner)
            lines, _ = self.self_lines(holder, operation, "owner_")
            return lines + ["%s &%s = owner_%s;" % (cpp, variable, "".join(".%s()" % accessor for accessor in accessors))], []
        if kind == "struct":
            # A plain structure is its own value: a method that changes it is given its place.
            if operation["const"]:
                return ["const %s %s = %s::fromC(self);" % (cpp, variable, ns)], []
            return ["%s::place(self, \"self\");" % ns, "%s %s = %s::fromC(*self);" % (cpp, variable, ns)], ["*self = %s::toC(%s);" % (ns, variable)]
        if operation["const"]:
            return ["const %s &%s = %s::value<%s>(self, \"self\");" % (cpp, variable, ns, cpp)], []
        return ["%s &%s = %s::mutableValue<%s>(self, \"self\");" % (cpp, variable, ns, cpp)], []

    def call(self, out, operation, kind, owner):
        where, ns, cpp = operation["cName"], self.ns, operation["cpp"]
        body = []
        # A callback the library keeps is taken first: whatever stops the call, it is released.
        for parameter in operation["parameters"]:
            if parameter["type"]["kind"] == "callback":
                callback = self.callbacks[parameter["type"]["name"]]
                c_name = self.c_parameter_name(operation, parameter)
                body.append("auto %s_ = %s::%s(%s);" % (c_name, ns, self.converter(callback), c_name))
        # A place of the caller is read into a value of the library before the call and written
        # from it after; a value of a class is the place itself.
        arguments, written = [], []
        for parameter in operation["parameters"]:
            c_name, described = self.c_parameter_name(operation, parameter), parameter["type"]
            if parameter.get("access") == "inout" and described["kind"] == "value":
                arguments.append("%s::mutableValue<%s>(%s, \"%s\")" % (ns, self.classes[described["class"]]["cpp"], c_name, c_name))
            elif parameter.get("access") == "inout":
                body.append("%s::place(%s, \"%s\");" % (ns, c_name, c_name))
                body.append("auto %s_ = %s;" % (c_name, self.from_c(described, "(*%s)" % c_name, where, c_name)))
                written.append("*%s = %s;" % (c_name, self.c_value(described, c_name + "_", where)))
                arguments.append(("&%s_" if described.get("cpp") == "pointer" else "%s_") % c_name)
            elif "field" in cpp and described["kind"] == "string" and described.get("cpp") == "pointer":
                # A text a value holds by its address has to outlive the value.
                arguments.append("%s::kept(%s::text(%s, %s_length, \"%s\"))" % (ns, ns, c_name, c_name, c_name))
            else:
                arguments.append(self.from_c(described, c_name, where))
        if kind == "constructor":
            arguments = ", ".join(arguments)
            if "peer" in (self.protocol_of(owner) or {}):
                # The object may be one's own: what it is made with is taken before anything of the
                # call is checked, so whatever stops the call, no later object is made with it.
                scope = "%s::%s" % (ns, self.protocol_scope(self.protocol_of(owner)))
                body.insert(0, "std::optional<%s::Origin> origin_ = %s::takeOrigin();" % (scope, scope))
                body.append("return %s::made<%s, %s>(%s);" % (scope, owner["cName"], owner["cpp"], ", ".join(["origin_"] + ([arguments] if arguments else []))))
            elif owner["kind"] == "object":
                root = self.root(owner["name"])
                body.append("return %s::given<%s, %s>(std::make_shared<%s>(%s));" % (ns, owner["cName"], root["cpp"], owner["cpp"], arguments))
            elif owner["kind"] == "struct":
                body.append("return %s::toC(%s(%s));" % (ns, owner["cpp"], arguments))
            elif owner.get("unique"):
                # Made where it stays: the class forbids its copy.
                body.append("return reinterpret_cast<%s *>(new %s(%s));" % (owner["cName"], owner["cpp"], arguments))
            else:
                body.append("return %s::copied<%s, %s>(%s(%s));" % (ns, owner["cName"], owner["cpp"], owner["cpp"], arguments))
            self.function(out, operation["cName"], operation["c"], body)
            return
        first = []  # what the function called is given before the arguments of the operation
        if kind == "base":
            # A method as the class has it: a function of the adapter finds which that is.
            lines, after = self.self_lines(owner, operation)
            body.extend(lines)
            callee, first = "%s::%s::%%s" % (ns, self.protocol_scope(self.protocol_of(owner))), ["self_"]
        elif kind == "method":
            lines, after = self.self_lines(owner, operation)
            body.extend(lines)
            written.extend(after)
            callee = "self_.%s"
            if owner["kind"] == "object" and cpp.get("access") == "protected":
                # What the class keeps for the classes derived from it is named through one.
                callee = "(self_.*&%s::%s::%s::%%s)" % (ns, self.protocol_scope(self.protocol_of(owner)), self.access(owner["name"]))
        elif kind == "static":
            callee = owner["cpp"] + "::%s"
        else:
            callee = self.d["namespace"] + "::%s"
        value = None  # what the operation writes: a field, or a place the library hands out
        if "field" in cpp:
            called = callee % cpp["field"]
            if operation["parameters"]:
                called, value = None, "%s = %s;" % (callee % cpp["field"], arguments[0])
        elif "assign" in cpp:
            called, value = None, "%s(%s) = %s;" % (callee % cpp["assign"], ", ".join(arguments[:-1]), arguments[-1])
        else:
            called = "%s(%s)" % (callee % cpp["name"], ", ".join(first + arguments))
        if value:
            body.append(value)
            body.extend(written)
        elif not written:
            body.append(self.to_c(operation["returns"], called, where))
        elif operation["returns"]["kind"] == "void":
            body.append("%s;" % called)
            body.extend(written)
        else:
            body.append("auto result_ = %s;" % called)
            body.extend(written)
            body.append(self.to_c(operation["returns"], "result_", where))
        self.function(out, operation["cName"], operation["c"], body)

    @staticmethod
    def c_parameter_name(operation, parameter):
        """The name a parameter of the description has among the parameters of the C function."""
        wanted = parameter["name"]
        out = []
        for index, char in enumerate(wanted):
            if char.isupper():
                before = wanted[index - 1] if index else ""
                after = wanted[index + 1] if index + 1 < len(wanted) else ""
                if index and (before.islower() or before.isdigit() or (before.isupper() and after.islower())):
                    out.append("_")
                out.append(char.lower())
            else:
                out.append(char)
        name = "".join(out)
        if not any(p["name"] == name for p in operation["c"]["parameters"]):
            stop("%s: the parameter '%s' is not among the parameters of the C function" % (operation["cName"], wanted))
        return name

    @staticmethod
    def converter(callback):
        """The function of the adapter that makes a function of the library from a callback."""
        return "from" + callback["cName"]

    def called_with(self, parameter, where):
        """The type a parameter of a callback has in the function the library calls."""
        described, kind = parameter["type"], parameter["type"]["kind"]
        if parameter.get("access") == "inout":
            return "%s &" % self.cpp_type(described, where)
        if kind in NUMBERS or kind in ("enum", "handle", "token"):
            return self.cpp_type(described, where)
        if kind == "string":
            # Whichever way the library writes the text a function of it is called with — a
            # std::string, a reference to one, a std::string_view — a view of it is given.
            return "const char *" if described.get("cpp") == "pointer" else "std::string_view"
        if kind == "object" and described.get("cpp") == "reference":
            return "%s &" % self.classes[described["class"]]["cpp"]
        if kind == "borrowed" and not described.get("nullable"):
            return "%s &" % self.classes[described["class"]]["cpp"]
        if kind in ("struct", "value", "list"):
            return "const %s &" % self.cpp_type(described, where)
        stop("%s: a parameter of the kind '%s' is not passed to a callback" % (where, kind))

    def lend(self, parameters, where, indent):
        """What a callback or a method of a protocol is called with, in the form of C, from the
        parameters the library calls it with: (the statements before the call, the arguments,
        the statements after it)."""
        ns, before, arguments, after = self.ns, [], [], []
        for parameter in parameters:
            described, name = parameter["type"], parameter["name"]
            kind = described["kind"]
            if parameter.get("access") == "inout" and kind == "value":
                arguments.append("reinterpret_cast<%s *>(&%s)" % (self.classes[described["class"]]["cName"], name))
            elif parameter.get("access") == "inout":
                # The place of the library is given as a place of C, and read back.
                before.append("auto %s_ = %s;" % (name, self.c_value(described, name, where)))
                arguments.append("&%s_" % name)
                after.append("%s = %s;" % (name, self.from_c(described, name + "_", where, name)))
            elif kind == "string" and described.get("cpp") == "pointer":
                arguments.extend(["%s" % name, "%s != nullptr ? std::strlen(%s) : 0" % (name, name)])
            elif kind == "string":
                arguments.extend(["%s.data()" % name, "%s.size()" % name])
            elif kind == "object":
                entry = self.classes[described["class"]]
                before.append("%s::Lent<%s> %sLent(%s);" % (ns, self.root(entry["name"])["cpp"], name, name))
                arguments.append("%sLent.as<%s>()" % (name, entry["cName"]))
            elif kind == "value":
                arguments.append("reinterpret_cast<const %s *>(&%s)" % (self.classes[described["class"]]["cName"], name))
            elif kind == "borrowed":
                arguments.append("reinterpret_cast<%s *>(&%s)" % (self.classes[described["class"]]["cName"], name))
            elif kind == "list":
                item = described["of"]
                if item["kind"] == "token":
                    arguments.extend(["%s.data()" % name, "%s.size()" % name])
                    continue
                if item["kind"] == "string":
                    made, c_item = "%s{item.data(), item.size()}" % self.runtime["string"]["cName"], self.runtime["string"]["cName"]
                elif item["kind"] == "object":
                    entry = self.classes[item["class"]]
                    root = self.root(entry["name"])["cpp"]
                    before.append("std::vector<%s::Box<%s>> %sBoxes_;" % (ns, root, name))
                    before.append("%sBoxes_.reserve(%s.size());" % (name, name))
                    before.append("for (const auto &item : %s) { %sBoxes_.push_back(%s::Box<%s>{item}); }" % (name, name, ns, root))
                    before.append("std::vector<%s *> %s_;" % (entry["cName"], name))
                    before.append("for (auto &box : %sBoxes_) { %s_.push_back(reinterpret_cast<%s *>(&box)); }" % (name, name, entry["cName"]))
                    arguments.extend(["%s_.data()" % name, "%s_.size()" % name])
                    continue
                elif item["kind"] == "value":
                    c_item = "const %s *" % self.classes[item["class"]]["cName"]
                    made = "reinterpret_cast<%s>(&item)" % c_item
                else:
                    made, c_item = self.c_value(item, "item", where), self.field_type(item, where)
                before.append("std::vector<%s> %s_;" % (c_item, name))
                before.append("%s_.reserve(%s.size());" % (name, name))
                before.append("for (const auto &item : %s) { %s_.push_back(%s); }" % (name, name, made))
                arguments.extend(["%s_.data()" % name, "%s_.size()" % name])
            else:
                arguments.append(self.c_value(described, name, where))
        return [indent + line for line in before], arguments, [indent + line for line in after]

    def returned(self, described, expression, where):
        """The expression that makes what a callback returns to the library from what it gave in C."""
        kind, ns = described["kind"], self.ns
        if kind in NUMBERS or kind == "token":
            return expression
        if kind == "string":
            return "%s::taken(%s)" % (ns, expression)
        if kind == "object":
            entry = self.classes[described["class"]]
            # Where the library takes the object by its address it keeps no owner of it.
            form = "adoptedAddress" if described.get("cpp") == "pointer" else "adopted"
            return "%s::%s<%s, %s>(%s, \"the result\", \"%s\")" % (ns, form, entry["cpp"], self.root(entry["name"])["cpp"], expression, entry["name"])
        return self.from_c(described, expression, where, "the result")

    @staticmethod
    def protocol_scope(protocol):
        """`ViewProtocol`: the namespace of the adapter that holds what a protocol is made of."""
        return "%sProtocol" % protocol["name"]

    def protocol_of(self, entry):
        """The protocol of the hierarchy of a class: a caller derives from any class of it. None of
        a class the library alone makes the objects of."""
        return self.made.get(self.root(entry["name"])["name"]) if entry["kind"] == "object" else None

    def methods_of(self, entry):
        """The methods of the table of its hierarchy that a class declares."""
        protocol = self.protocol_of(entry)
        return [method for method in protocol["methods"] if method["class"] == entry["name"]] if protocol else []

    @staticmethod
    def access(name):
        """`ViewAccess`: the class of the adapter that names what a class of the library keeps for
        the classes derived from it."""
        return "%sAccess" % name

    def made_signature(self, protocol, entry):
        """The function of the C ABI that makes an object of a class from a table of its methods."""
        return "%s *%s(const %s *methods, void *self, void (*release)(void *self))" % (entry["cName"], protocol["create"], protocol["cName"])

    @staticmethod
    def begin_signature(protocol):
        """The function of the C ABI that lays a table over the object that is made next."""
        return "void %s(const %s *methods, void *self, void (*release)(void *self))" % (protocol["begin"], protocol["cName"])

    @staticmethod
    def peer_signature(protocol, entry):
        """The function of the C ABI that names the peer of an object made for one."""
        return "void %s(%s *self, const %s *methods, void *peer, void (*retain)(void *peer), void (*release)(void *peer))" % (
            protocol["peer"]["attach"], entry["cName"], protocol["cName"])

    def protocol_function(self, protocol):
        """`scriptFromMethods`: what makes an object of a protocol from its table."""
        return protocol["name"][:1].lower() + protocol["name"][1:] + "FromMethods"

    def protocol_declaration(self, protocol):
        return "std::shared_ptr<%s> %s(const %s &methods, void *self, void (*release)(void *self))" % (
            protocol["cpp"], self.protocol_function(protocol), protocol["cName"])

    @staticmethod
    def protocol_self_name(protocol):
        """`scriptSelf`: what gives the `self` an object of a protocol was made with."""
        return protocol["name"][:1].lower() + protocol["name"][1:] + "Self"

    def protocol_self_declaration(self, protocol):
        return "void *%s(%s &object)" % (self.protocol_self_name(protocol), protocol["cpp"])

    def overridden(self, protocol, method):
        """A method of a protocol as the library declares it: (its parameters with their types,
        their names, the type of its result, ` const` or nothing)."""
        where = protocol["cName"]
        written = split_arguments(method["cpp"]["signature"][1:-1])
        if len(written) != len(method["parameters"]):
            stop("%s.%s: its parameters are not those of its declaration" % (where, method["name"]))
        declared = ", ".join(self.declare(t, p["name"]) for t, p in zip(written, method["parameters"]))
        names = ", ".join(p["name"] for p in method["parameters"])
        return declared, names, self.cpp_type(method["returns"], where), " const" if method["cpp"]["const"] else ""

    def table_source(self, protocol):
        """An object of the library whose methods are the functions of a table: of a class the
        description does not export (the script of a game), made by the C++ code of the library.
        The types of the methods are written as the library writes them: they override its own."""
        d, ns, where = self.d, self.ns, protocol["cName"]
        name = protocol["name"] + "FromMethods"
        out = []
        add = out.append
        add("namespace %s {" % self.protocol_scope(protocol))
        add("    using namespace %s;" % d["namespace"])
        add("")
        add("    class %s final : public %s {" % (name, protocol["cpp"]))
        add("    public:")
        add("        %s(const %s &methods, void *self, void (*release)(void *self))" % (name, protocol["cName"]))
        add("            : m_methods(methods)")
        add("            , m_self(self)")
        add("            , m_release(release) {}")
        add("")
        add("        ~%s() override {" % name)
        add("            if (m_release != nullptr) { m_release(m_self); }")
        add("        }")
        for method in protocol["methods"]:
            declared, names, result, const = self.overridden(protocol, method)
            add("")
            add("        %s(%s)%s override {" % (self.declare(result, method["cpp"]["name"]), declared, const))
            add("            if (m_methods.%s == nullptr) { return%s; }" % (method["cName"], "" if result == "void" else " {}"))
            before, arguments, after = self.lend(method["parameters"], where, "            ")
            out.extend(before)
            called = "m_methods.%s(%s)" % (method["cName"], ", ".join(["m_self"] + arguments))
            if result == "void":
                add("            %s;" % called)
                out.extend(after)
            else:
                add("            auto result_ = %s;" % called)
                out.extend(after)
                add("            return %s;" % self.returned(method["returns"], "result_", where))
            add("        }")
        add("")
        add("        void *self() const {")
        add("            return m_self;")
        add("        }")
        add("")
        add("    private:")
        add("        %s m_methods;" % protocol["cName"])
        add("        void *m_self;")
        add("        void (*m_release)(void *self);")
        add("    };")
        add("} // namespace %s" % self.protocol_scope(protocol))
        add("")
        return out

    def made_source(self, protocol):
        """The objects of a class a caller derives from, and of every class derived from it: each
        with the methods of a table over the ones of its class. Such an object owns the `self` it
        was made with, or — made for a peer — is owned by it.

        A class derived from the class of the protocol may add methods to the table: they are laid
        over an object of a class derived from it alone, one layer (`ControlMethods`) over the
        layer of the class of the protocol."""
        d, ns = self.d, self.ns
        cpp, table = protocol["cpp"], protocol["cName"]
        # The classes with methods in the table, the class of the protocol first, and the methods
        # of each as the library declares them.
        layers = {}
        for method in protocol["methods"]:
            layers.setdefault(method["class"], []).append((method,) + self.overridden(protocol, method))
        out = []
        add = out.append
        add("namespace %s {" % self.protocol_scope(protocol))
        add("    using namespace %s;" % d["namespace"])
        add("")
        for entry in d["classes"]:
            if self.protocol_of(entry) is not protocol:
                continue
            kept = sorted({operation["cpp"]["name"] for operation, _ in self.operations(entry) if operation["cpp"].get("access") == "protected"})
            named = list(dict.fromkeys([method["cpp"]["name"] for method, *_ in layers.get(entry["name"], [])] + kept))
            if not named:
                continue
            add("    // What %s keeps for the classes derived from it, named for the functions of the C ABI." % entry["name"])
            add("    struct %s : %s {" % (self.access(entry["name"]), entry["cpp"]))
            for member in named:
                add("        using %s::%s;" % (entry["cpp"], member))
            add("    };")
            add("")
        add("    // What an object of one's own is made with: the table of its methods and the `self` they are")
        add("    // called with, which is let go with this when no object came to own it — or, of one made for")
        add("    // a peer (an object of the caller that owns it), nothing yet: the peer names itself and its")
        add("    // table next.")
        add("    struct Origin {")
        add("        std::unique_ptr<const %s> methods;" % table)
        add("        void *self = nullptr;")
        add("        void (*release)(void *self) = nullptr;")
        add("        bool peer = false;")
        add("")
        add("        Origin() = default;")
        add("        Origin(Origin &&other) noexcept")
        add("            : methods(std::move(other.methods))")
        add("            , self(other.self)")
        add("            , release(std::exchange(other.release, nullptr))")
        add("            , peer(other.peer) {}")
        add("        Origin &operator=(Origin &&) = delete;")
        add("        ~Origin() {")
        add("            if (release != nullptr) { release(self); }")
        add("        }")
        add("    };")
        add("")
        add("    Origin originOf(const %s *methods, void *self, void (*release)(void *self)) {" % table)
        add("        Origin origin;")
        add("        origin.self = self;")
        add("        origin.release = release;")
        required = [method["cName"] for method in protocol["methods"] if method.get("pure")]
        add("        if (%s) {" % " || ".join(["methods == nullptr"] + ["methods->%s == nullptr" % method for method in required]))
        add("            throw Failure {%s, \"%s\"};" % (self.codes["NullArgument"], (
            "'methods' is null, or has no %s" % ", ".join(required)) if required else "'methods' is null"))
        add("        }")
        add("        origin.methods = std::make_unique<const %s>(*methods);" % table)
        add("        return origin;")
        add("    }")
        add("")
        add("    // An object of one's own, whatever class of the library it is of: the methods of its table")
        add("    // stand over the ones of the class.")
        add("    class Made : public Peered<%s> {" % cpp)
        add("    public:")
        add("        const %s *methods() const {" % table)
        add("            return m_methods;")
        add("        }")
        add("")
        add("        void *self() const {")
        add("            return m_self;")
        add("        }")
        add("")
        add("        // Names the peer of an object made for one. The table of a peer is the peer's, and")
        add("        // outlives the object.")
        add("        void attach(const %s *methods, void *peer, void (*retain)(void *peer), void (*release)(void *peer)) {" % table)
        add("            peerBox.peer = peer;")
        add("            peerBox.retain = retain;")
        add("            peerBox.release = release;")
        add("            m_methods = methods;")
        add("            m_self = peer;")
        add("        }")
        add("")
        add("    protected:")
        add("        Made(Origin &origin, %s &object)" % cpp)
        add("            : m_methods(origin.methods.get())")
        add("            , m_copied(std::move(origin.methods))")
        add("            , m_self(origin.self)")
        add("            , m_release(std::exchange(origin.release, nullptr)) {")
        add("            if (origin.peer) {")
        add("                // The reference of the object is a part of it: it names the object and owns nothing.")
        add("                peerBox.box.object = std::shared_ptr<%s>(std::shared_ptr<%s>(), &object);" % (cpp, cpp))
        add("            }")
        add("        }")
        add("")
        add("        // An object that owns its `self` lets it go; a peer is what lets its object go.")
        add("        ~Made() {")
        add("            if (m_release != nullptr) { m_release(m_self); }")
        add("        }")
        add("")
        add("        const %s *m_methods;" % table)
        add("")
        add("    private:")
        add("        std::unique_ptr<const %s> m_copied;" % table)
        add("        void *m_self;")
        add("        void (*m_release)(void *self);")
        add("    };")
        add("")
        below = None  # the layer the next one is laid over
        for name, methods in layers.items():
            self.methods_layer(out, protocol, name, methods, below)
            below = name + "Methods"
        add("    // An object of one's own of a class of the library.")
        add("    template<typename Base>")
        add("    class MadeOf final : public %s<Base> {" % below)
        add("    public:")
        add("        using %s<Base>::%s;" % (below, below))
        add("    };")
        add("")
        if "peer" in protocol:
            add("    // What the next object of the thread is made with, when it is to be one of one's own")
            add("    // (%s, %s)." % (protocol["begin"], protocol["peer"]["begin"]))
            add("    std::optional<Origin> &pendingOrigin() {")
            add("        thread_local std::optional<Origin> pending;")
            add("        return pending;")
            add("    }")
            add("")
            add("    void begin(Origin origin) {")
            add("        if (pendingOrigin()) {")
            add("            throw Failure {%s, \"a %s was begun on this thread and was not made\"};" % (self.codes["Failed"], protocol["class"]))
            add("        }")
            add("        pendingOrigin().emplace(std::move(origin));")
            add("    }")
            add("")
            add("    // What makes an object asks before anything of its call is checked: whatever stops the")
            add("    // call, no later object is made with what it did not ask for.")
            add("    std::optional<Origin> takeOrigin() {")
            add("        std::optional<Origin> origin = std::move(pendingOrigin());")
            add("        pendingOrigin().reset();")
            add("        return origin;")
            add("    }")
            add("")
            add("    // An object of a class: the class of the library alone, or an object of one's own — of one")
            add("    // made for a peer the reference is a part of it.")
            add("    template<typename Handle, typename Class, typename... Arguments>")
            add("    Handle *made(std::optional<Origin> &origin, Arguments &&...arguments) {")
            add("        if (!origin) {")
            add("            return %s::given<Handle, %s>(std::make_shared<Class>(std::forward<Arguments>(arguments)...));" % (ns, cpp))
            add("        }")
            add("        if (!origin->peer) {")
            add("            return %s::given<Handle, %s>(std::make_shared<MadeOf<Class>>(*origin, std::forward<Arguments>(arguments)...));" % (ns, cpp))
            add("        }")
            add("        auto *object = new MadeOf<Class>(*origin, std::forward<Arguments>(arguments)...);")
            add("        return reinterpret_cast<Handle *>(&object->peerBox.box);")
            add("    }")
            add("")
        add("} // namespace %s" % self.protocol_scope(protocol))
        add("")
        return out

    def methods_layer(self, out, protocol, name, methods, below):
        """The methods of the table that one class declares, over the objects of the classes derived
        from it: how each is called, the layer of an object of one's own that does it, and each
        method as the class itself has it."""
        ns, where = self.ns, protocol["cName"]
        entry = self.classes[name]
        cpp, handle, layer, base = entry["cpp"], entry["cName"], name + "Methods", name + "Base"
        based = [found for found in methods if "base" in found[0]]
        add = out.append

        def called(method):
            return "call" + method["cpp"]["name"][:1].upper() + method["cpp"]["name"][1:]

        add("    // The methods of a %s in a table, each called for its object as the library calls its own." % name)
        for method, declared, names, result, const in methods:
            given = ["made_.self()"]
            add("    %s(%s) {" % (self.declare(result, called(method)),
                                 ", ".join(["const Made &made_", "%s &object_" % cpp] + ([declared] if declared else []))))
            if method.get("object"):
                # The object is lent to its own method: by what owns it, or as the part of it a peer holds.
                add("        %s::Lent<%s> %sLent(object_, made_.peerBox);" % (ns, protocol["cpp"], method["object"]))
                given.append("%sLent.as<%s>()" % (method["object"], handle))
            else:
                add("        static_cast<void>(object_);")
            before, arguments, after = self.lend(method["parameters"], where, "        ")
            out.extend(before)
            call = "made_.methods()->%s(%s)" % (method["cName"], ", ".join(given + arguments))
            if result == "void":
                add("        %s;" % call)
                out.extend(after)
            else:
                add("        auto result_ = %s;" % call)
                out.extend(after)
                add("        return %s;" % self.returned(method["returns"], "result_", where))
            add("    }")
            add("")
        if based:
            add("    // The methods of a %s as its class has them, which an object of one's own gives out for the" % name)
            add("    // table to call (`base`).")
            add("    class %s {" % base)
            add("    public:")
            for method, declared, names, result, const in based:
                add("        virtual %s(%s)%s = 0;" % (self.declare(result, method["base"]["cpp"]["name"]), declared, const))
            add("")
            add("    protected:")
            add("        ~%s() = default;" % base)
            add("    };")
            add("")
        holds = ["public " + base] if based else []
        if below is None:
            add("    // An object of a class of the library with the methods of its table over the ones of a %s." % name)
            add("    template<typename Base>")
            add("    class %s : public Base, %s {" % (layer, ", ".join(["public Made"] + holds)))
            add("    public:")
            add("        template<typename... Arguments>")
            add("        explicit %s(Origin &origin, Arguments &&...arguments)" % layer)
            add("            : Base(std::forward<Arguments>(arguments)...)")
            add("            , Made(origin, *this) {}")
        else:
            add("    // And over the ones of a %s, of an object of a class derived from it: of any other the layer" % name)
            add("    // is nothing.")
            add("    template<typename Base, bool = std::is_base_of_v<%s, Base>>" % cpp)
            add("    class %s : public %s<Base> {" % (layer, below))
            add("    public:")
            add("        using %s<Base>::%s;" % (below, below))
            add("    };")
            add("")
            add("    template<typename Base>")
            add("    class %s<Base, true> : %s {" % (layer, ", ".join(["public %s<Base>" % below] + holds)))
            add("    public:")
            add("        using %s<Base>::%s;" % (below, below))
        for method, declared, names, result, const in methods:
            member = method["cpp"]["name"]
            this = "const_cast<%s &>(*this)" % layer if const else "*this"
            entry_ = "this->Made::m_methods->%s" % method["cName"]
            add("")
            add("        %s(%s)%s override {" % (self.declare(result, member), declared, const))
            add("            if (this->Made::m_methods == nullptr || %s == nullptr) { return%s; }" % (
                entry_, " Base::%s(%s)" % (member, names) if "base" in method else "" if result == "void" else " {}"))
            add("            return %s::%s(%s);" % (self.protocol_scope(protocol), called(method), ", ".join(["*this", this] + ([names] if names else []))))
            add("        }")
            if "base" in method:
                add("")
                add("        %s(%s)%s override {" % (self.declare(result, method["base"]["cpp"]["name"]), declared, const))
                add("            return Base::%s(%s);" % (member, names))
                add("        }")
        add("    };")
        add("")
        if based:
            add("    // A method as the class has it: of an object of one's own the one its table stands over, of")
            add("    // any other its own.")
        for method, declared, names, result, const in based:
            add("    %s(%s) {" % (self.declare(result, method["base"]["cpp"]["name"]), ", ".join(["%s &object_" % cpp] + ([declared] if declared else []))))
            add("        if (auto *made = dynamic_cast<%s *>(&object_)) { return made->%s(%s); }" % (base, method["base"]["cpp"]["name"], names))
            add("        return (object_.*&%s::%s)(%s);" % (self.access(name), method["cpp"]["name"], names))
            add("    }")
            add("")

    def source(self, runtime_header):
        d, prefix, ns = self.d, self.prefix, self.ns
        functions = self.runtime["functions"]
        out = []
        add = out.append
        add("// The adapter of the C ABI of %s: every function of %s written over the library." % (d["library"], self.abi["header"]))
        add("// Written by bindings/c/generate.py from the description of the API; not edited by hand.")
        add("")
        add("#include \"%s\"" % self.abi["header"])
        add("")
        add("#include \"%s\"" % runtime_header)
        add("")
        headers = list(d["headers"])
        for entry in d["enums"] + d["handles"] + d["structs"] + d["protocols"] + d["classes"] + d["namespaces"]:
            if entry["header"] and entry["header"] not in headers:
                headers.append(entry["header"])
        for header in headers:
            add("#include \"%s\"" % header)
        add("")
        add("#include <algorithm>")
        add("#include <cstdint>")
        add("#include <cstring>")
        add("#include <functional>")
        add("#include <iterator>")
        add("#include <memory>")
        add("#include <optional>")
        add("#include <string>")
        add("#include <string_view>")
        add("#include <type_traits>")
        add("#include <utility>")
        add("#include <vector>")
        add("")
        add("namespace %s {" % ns)
        add("")
        add("namespace {")
        add("")

        for enum in d["enums"] + self.imported_enums:
            add("[[maybe_unused]] %s as%s(%s value, const char *name) {" % (enum["cpp"], enum["name"].replace(".", ""), enum["cName"]))
            if enum["open"]:
                add("    (void)name;")
                add("    return static_cast<%s>(value);" % enum["cpp"])
            else:
                if enum["flags"]:
                    mask = 0
                    for case in enum["cases"]:
                        mask |= case["value"]
                    add("    if ((static_cast<uint64_t>(value) & ~UINT64_C(%d)) == 0) {" % mask)
                    add("        return static_cast<%s>(value);" % enum["cpp"])
                    add("    }")
                else:
                    add("    switch (value) {")
                    for value in sorted({case["value"] for case in enum["cases"]}):
                        add("        case %s:" % literal(value, enum["underlying"]))
                    add("            return static_cast<%s>(value);" % enum["cpp"])
                    add("        default:")
                    add("            break;")
                    add("    }")
                add("    throw Failure {%s, std::string(\"'\") + name + \"' is no value of %s\"};" % (self.codes["InvalidArgument"], enum["name"]))
            add("}")
            add("")

        # A structure that holds another is converted by the functions of the other: declared first.
        for struct in d["structs"] + self.imported_structs:
            add("[[maybe_unused]] %s fromC(const %s &value);" % (struct["cpp"], struct["cName"]))
            add("[[maybe_unused]] %s toC(const %s &value);" % (struct["cName"], struct["cpp"]))
        if d["structs"] or self.imported_structs:
            add("")
        for struct in d["structs"] + self.imported_structs:
            where = struct["name"]
            add("%s fromC(const %s &value) {" % (struct["cpp"], struct["cName"]))
            add("    %s result;" % struct["cpp"])
            for field in struct["fields"]:
                if field["type"]["kind"] == "array":
                    add("    std::copy(std::begin(value.%s), std::end(value.%s), std::begin(result.%s));" % ((field["name"],) * 3))
                else:
                    add("    result.%s = %s;" % (field["name"], self.from_c(field["type"], "value." + field["name"], where, field["name"])))
            add("    return result;")
            add("}")
            add("")
            add("%s toC(const %s &value) {" % (struct["cName"], struct["cpp"]))
            add("    %s result;" % struct["cName"])
            for field in struct["fields"]:
                if field["type"]["kind"] == "array":
                    add("    std::copy(std::begin(value.%s), std::end(value.%s), std::begin(result.%s));" % ((field["name"],) * 3))
                else:
                    add("    result.%s = %s;" % (field["name"], self.c_value(field["type"], "value." + field["name"], where)))
            add("    return result;")
            add("}")
            add("")

        for callback in d["callbacks"]:
            where = callback["cName"]
            types = [self.called_with(p, where) for p in callback["parameters"]]
            names = [p["name"] for p in callback["parameters"]]
            result = self.cpp_type(callback["returns"], where)
            function_type = "std::function<%s(%s)>" % (result, ", ".join(types))
            declared = ", ".join(self.declare(t, n) for t, n in zip(types, names))
            retained = callback["lifetime"] == "retained"
            add("[[maybe_unused]] %s %s(%s callback) {" % (function_type, self.converter(callback), callback["cName"]))
            if retained:
                add("    std::shared_ptr<Kept> kept = keep(callback.context, callback.release);")
            add("    if (callback.invoke == nullptr) {")
            add("        return nullptr;")
            add("    }")
            capture = "kept, invoke = callback.invoke" if retained else "callback"
            add("    return [%s](%s)%s {" % (capture, declared, " -> " + result if result != "void" else ""))
            before, arguments, after = self.lend(callback["parameters"], where, "        ")
            out.extend(before)
            called = "%s(%s)" % ("invoke" if retained else "callback.invoke", ", ".join(["kept->context" if retained else "callback.context"] + arguments))
            if result == "void":
                add("        %s;" % called)
                out.extend(after)
            else:
                add("        auto result_ = %s;" % called)
                out.extend(after)
                add("        return %s;" % self.returned(callback["returns"], "result_", where))
            add("    };")
            add("}")
            add("")

        for protocol in d["protocols"]:
            out.extend(self.made_source(protocol) if "class" in protocol else self.table_source(protocol))

        add("} // namespace")
        add("")
        for protocol in self.tables:
            made = "%s::%sFromMethods" % (self.protocol_scope(protocol), protocol["name"])
            add("%s {" % self.protocol_declaration(protocol))
            add("    try {")
            add("        return std::make_shared<%s>(methods, self, release);" % made)
            add("    } catch (...) {")
            add("        // The object was not made: what it was to hold is let go, as it would with it.")
            add("        if (release != nullptr) { release(self); }")
            add("        throw;")
            add("    }")
            add("}")
            add("")
            add("%s {" % self.protocol_self_declaration(protocol))
            add("    auto *made = dynamic_cast<%s *>(&object);" % made)
            add("    return made != nullptr ? made->self() : nullptr;")
            add("}")
            add("")
        add("} // namespace %s" % ns)
        add("")
        add("extern \"C\" {")
        add("")
        add("%s {" % self.signature(functions["abiVersion"]["cName"], functions["abiVersion"]["c"]))
        add("    %s::entered(\"%s\");" % (ns, functions["abiVersion"]["cName"]))
        add("    return %s_ABI_VERSION;" % self.macro)
        add("}")
        add("")
        add("%s {" % self.signature(functions["apiSignature"]["cName"], functions["apiSignature"]["c"]))
        add("    %s::entered(\"%s\");" % (ns, functions["apiSignature"]["cName"]))
        add("    return %s_API_SIGNATURE;" % self.macro)
        add("}")
        add("")

        def constants(entry, scope):
            for constant in entry["constants"]:
                read = "%s::%s" % (scope, constant["cpp"]["name"])
                self.function(out, constant["cName"], constant["c"], [self.to_c(constant["type"], read, constant["cName"])])

        for struct in d["structs"]:
            self.function(out, struct["default"], {"returns": struct["cName"], "parameters": []}, ["return %s::toC(%s());" % (ns, struct["cpp"])])
            constants(struct, struct["cpp"])
            for operation, kind in self.operations(struct):
                self.call(out, operation, kind, struct)

        objects = [entry for entry in d["classes"] if entry["kind"] == "object"]
        for entry in d["classes"]:
            c_name, cpp, lifetime = entry["cName"], entry["cpp"], entry.get("lifetime", {})
            pointer, constant = c_name + " *", "const " + c_name + " *"
            if entry["kind"] == "object" and lifetime:
                self.function(out, lifetime["retain"], {"returns": pointer, "parameters": [{"type": constant, "name": "self"}]}, [
                    "return %s::retained<%s, %s>(self, \"self\");" % (ns, c_name, cpp),
                ])
                self.function(out, lifetime["release"], {"returns": "void", "parameters": [{"type": pointer, "name": "self"}]}, [
                    "%s::released<%s>(self, \"self\");" % (ns, cpp),
                ])
                # The classes derived from this one, the farthest first: an object is of the first it is of.
                derived_classes = [derived for derived in reversed(objects) if derived is not entry and self.root(derived["name"]) is entry]
                held = "%s::object<%s, %s>(self, \"self\", \"%s\")" % (ns, cpp, cpp, entry["name"])
                # A class nothing derives from still answers only for a reference that holds one.
                body = ["%s &self_ = %s;" % (cpp, held)] if derived_classes else ["static_cast<void>(%s);" % held]
                for derived in derived_classes:
                    body.append("if (dynamic_cast<const %s *>(&self_) != nullptr) {" % derived["cpp"])
                    body.append("    return \"%s\";" % derived["name"])
                    body.append("}")
                body.append("return \"%s\";" % entry["name"])
                self.function(out, lifetime["className"], {"returns": "const char *", "parameters": [{"type": constant, "name": "self"}]}, body)
                self.function(out, lifetime["identity"], {"returns": "uint64_t", "parameters": [{"type": constant, "name": "self"}]}, [
                    "return static_cast<uint64_t>(reinterpret_cast<uintptr_t>(&%s::object<%s, %s>(self, \"self\", \"%s\")));" % (ns, cpp, cpp, entry["name"]),
                ])
            elif entry["kind"] == "object":
                cast, root = entry["cast"], self.classes[entry["cast"]["from"]]
                self.function(out, cast["cName"], {"returns": pointer, "parameters": [{"type": root["cName"] + " *", "name": "self"}]}, [
                    "const bool is = dynamic_cast<%s *>(%s::boxOf<%s>(self, \"self\").object.get()) != nullptr;" % (cpp, ns, root["cpp"]),
                    "return is ? reinterpret_cast<%s>(self) : nullptr;" % pointer,
                ])
            elif entry["kind"] == "value":
                if not entry.get("unique"):
                    self.function(out, lifetime["copy"], {"returns": pointer, "parameters": [{"type": constant, "name": "self"}]}, [
                        "return %s::copied<%s, %s>(%s::value<%s>(self, \"self\"));" % (ns, c_name, cpp, ns, cpp),
                    ])
                self.function(out, lifetime["release"], {"returns": "void", "parameters": [{"type": pointer, "name": "self"}]}, [
                    "delete reinterpret_cast<%s *>(self);" % cpp,
                ])
            constants(entry, cpp)
            for operation, kind in self.operations(entry):
                self.call(out, operation, kind, entry)
            for protocol in d["protocols"]:
                if protocol.get("class") != entry["name"]:
                    continue
                root, scope = self.root(entry["name"])["cpp"], "%s::%s" % (ns, self.protocol_scope(protocol))
                required = [method for method in protocol["methods"] if method.get("pure")]
                # Whatever stops the call, what the object was to hold is let go (Origin).
                self.guarded(out, protocol["create"], self.made_signature(protocol, entry), [
                    "%s::Origin origin_ = %s::originOf(methods, self, release);" % (scope, scope),
                    "return %s::given<%s, %s>(std::make_shared<%s::MadeOf<%s>>(origin_));" % (ns, c_name, root, scope, cpp),
                ], True)
                if "begin" in protocol:
                    self.guarded(out, protocol["begin"], self.begin_signature(protocol), [
                        "%s::begin(%s::originOf(methods, self, release));" % (scope, scope),
                    ], False)
                self.function(out, protocol["self"], {"returns": "void *", "parameters": [{"type": constant, "name": "self"}]}, [
                    "auto *made_ = dynamic_cast<%s::Made *>(&%s::object<%s, %s>(self, \"self\", \"%s\"));" % (
                        scope, ns, cpp, root, entry["name"]),
                    "return made_ != nullptr ? made_->self() : nullptr;",
                ])
                if "peer" in protocol:
                    peer = protocol["peer"]
                    self.function(out, peer["begin"], {"returns": "void", "parameters": []}, [
                        "%s::Origin origin_;" % scope,
                        "origin_.peer = true;",
                        "%s::begin(std::move(origin_));" % scope,
                    ])
                    attach = [
                        "const %s::Box<%s> &box_ = %s::boxOf<%s>(self, \"self\");" % (ns, root, ns, root),
                        "auto *made_ = %s::ofPeer(box_) ? dynamic_cast<%s::Made *>(box_.object.get()) : nullptr;" % (ns, scope),
                        "if (made_ == nullptr || made_->peerBox.peer != nullptr) {",
                        "    throw %s::Failure {%s, \"'self' is not a %s made for a peer (%s), or has its peer\"};" % (
                            ns, self.codes["InvalidArgument"], entry["name"], peer["begin"]),
                        "}",
                        "if (peer == nullptr || retain == nullptr || release == nullptr) {",
                        "    throw %s::Failure {%s, \"'peer', 'retain' or 'release' is null\"};" % (ns, self.codes["NullArgument"]),
                        "}",
                    ]
                    if required:
                        attach += [
                            "if (methods != nullptr && (%s)) {" % " || ".join("methods->%s == nullptr" % method["cName"] for method in required),
                            "    throw %s::Failure {%s, \"'methods' has no %s\"};" % (
                                ns, self.codes["NullArgument"], ", ".join(method["cName"] for method in required)),
                            "}",
                        ]
                    attach.append("made_->attach(methods, peer, retain, release);")
                    self.guarded(out, peer["attach"], self.peer_signature(protocol, entry), attach, False)
                    self.function(out, peer["object"], {"returns": "void *", "parameters": [{"type": constant, "name": "self"}]}, [
                        "const %s::PeerBox<%s> *peer_ = %s::peerOf(%s::object<%s, %s>(self, \"self\", \"%s\"));" % (
                            ns, root, ns, ns, cpp, root, entry["name"]),
                        "return peer_ != nullptr ? peer_->peer : nullptr;",
                    ])
                    self.function(out, peer["destroy"], {"returns": "void", "parameters": [{"type": pointer, "name": "self"}]}, [
                        "const %s::Box<%s> &box_ = %s::boxOf<%s>(self, \"self\");" % (ns, root, ns, root),
                        "if (!%s::ofPeer(box_)) {" % ns,
                        "    throw %s::Failure {%s, \"'self' is not the reference of a %s its peer owns\"};" % (
                            ns, self.codes["InvalidArgument"], entry["name"]),
                        "}",
                        "%s *object_ = box_.object.get();" % root,
                        "if (!object_->weak_from_this().expired()) {",
                        "    throw %s::Failure {%s, \"the library holds the %s, and so its peer: the peer lets it go when nothing holds the peer\"};" % (
                            ns, self.codes["Failed"], entry["name"]),
                        "}",
                        "delete object_;",
                    ])
            for method in self.methods_of(entry):
                if "base" in method:
                    self.call(out, method["base"], "base", entry)

        for namespace in d["namespaces"]:
            constants(namespace, d["namespace"])
            for operation in namespace["functions"]:
                self.call(out, operation, "function", None)

        constants(d, d["namespace"])
        for operation in d["functions"]:
            self.call(out, operation, "function", None)

        add("}")
        return "\n".join(out) + "\n"

    def protocols(self):
        """The header the C++ code of the library takes the objects of its protocols from."""
        d = self.d
        out = []
        add = out.append
        add("// The objects of the protocols of %s made from the tables of its C ABI, for the C++ code" % d["library"])
        add("// that hands them to the library. Written by bindings/c/generate.py; not edited by hand.")
        add("")
        add("#pragma once")
        add("")
        add("#include \"%s\"" % self.abi["header"])
        add("")
        for header in dict.fromkeys(protocol["header"] for protocol in self.tables):
            add("#include \"%s\"" % header)
        add("")
        add("#include <memory>")
        add("")
        add("namespace %s {" % self.ns)
        for protocol in self.tables:
            add("")
            add("// A %s whose methods are the functions of the table, each called with `self`. `release` is" % protocol["name"])
            add("// called once, with `self`, when the last owner of the object lets it go — and at once when")
            add("// the object could not be made.")
            add("%s;" % self.protocol_declaration(protocol))
            add("")
            add("// The `self` an object made from a table was made with; null for any other %s." % protocol["name"])
            add("%s;" % self.protocol_self_declaration(protocol))
        add("")
        add("} // namespace %s" % self.ns)
        return "\n".join(out) + "\n"

    def runtime_files(self):
        """The runtime of the adapter under the names of this library: (file name, text) of the
        header and of the source."""
        codes, functions = self.codes, self.runtime["functions"]
        words = {
            "MODULE": self.ns,
            "HEADER": self.abi["header"],
            "RUNTIME_HEADER": self.ns + "Runtime.hpp",
            "ERROR": self.error["cName"],
            "STRING": self.runtime["string"]["cName"],
            "ERROR_NONE": codes["None"],
            "ERROR_NULL_ARGUMENT": codes["NullArgument"],
            "ERROR_INVALID_ARGUMENT": codes["InvalidArgument"],
            "ERROR_FAILED": codes["Failed"],
            "ERROR_TAKE": functions["errorTake"]["cName"],
            "STRING_RELEASE": functions["stringRelease"]["cName"],
            "STRING_CREATE": functions["stringCreate"]["cName"],
            "LIST_RELEASE": functions["listRelease"]["cName"],
        }
        folder = os.path.join(os.path.dirname(os.path.abspath(__file__)), "src")
        result = []
        for template, name in (("Runtime.hpp.in", self.ns + "Runtime.hpp"), ("Runtime.cpp.in", self.ns + "Runtime.cpp")):
            with open(os.path.join(folder, template), encoding="utf-8") as file:
                written = file.read()
            for word, value in words.items():
                written = written.replace("@%s@" % word, value)
            result.append((name, written))
        return result

    def modulemap(self, written):
        """The module of the header, and of the headers of the library written by hand that lie
        next to it (the tables no description gives)."""
        headers = [os.path.basename(self.abi["header"])] + list(written)
        return "module %s {\n%s    export *\n}\n" % (self.abi["module"], "".join("    header \"%s\"\n" % header for header in headers))


def write(path, text):
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    with open(path, "w", encoding="utf-8", newline="\n") as file:
        file.write(text)


def main():
    parser = argparse.ArgumentParser(description="Writes the C header and the adapter of a library from the description of its API.")
    parser.add_argument("--description", required=True, help="the description of the API (.api.json)")
    parser.add_argument("--header", help="the C header to write")
    parser.add_argument("--source", help="the adapter to write (.cpp)")
    parser.add_argument("--runtime", help="the folder to write the runtime of the adapter into (<Module>Runtime.hpp, .cpp)")
    parser.add_argument("--modulemap", help="the module map to write next to the header")
    parser.add_argument("--module-header", action="append", default=[],
                        help="a header written by hand that lies next to the generated one and is a part of the module")
    parser.add_argument("--protocols", help="the C++ header of the objects made from the tables of the protocols")
    arguments = parser.parse_args()

    with open(arguments.description, encoding="utf-8") as file:
        generator = Generator(json.load(file))
    if arguments.header:
        write(arguments.header, generator.header())
    if arguments.source:
        write(arguments.source, generator.source(generator.ns + "Runtime.hpp"))
    if arguments.runtime:
        for name, text in generator.runtime_files():
            write(os.path.join(arguments.runtime, name), text)
    if arguments.modulemap:
        write(arguments.modulemap, generator.modulemap(arguments.module_header))
    if arguments.protocols:
        write(arguments.protocols, generator.protocols())


if __name__ == "__main__":
    main()
