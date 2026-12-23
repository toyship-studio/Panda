#!/usr/bin/env python3
"""Writes the C ABI of a library from the description of its API: the header and the adapter.

    generate.py --description PandaUI.api.json --header <dir>/CPandaUI/CPandaUI.h
                --source <dir>/CPandaUI.cpp [--modulemap <dir>/CPandaUI/module.modulemap]

The header declares what a caller in another language uses: the types and one function per
operation of the description. The source is the adapter: the same functions written in C++ over
the library, with the checks of what a caller passes and the catch no exception gets through. The
module map lets a compiler that reads C through Clang modules (Swift) import the header by name.

Reads the description only (bindings/api/extract.py writes it); the same description gives the
same files. Only the Python standard library is needed.
"""

import argparse
import json
import os
import sys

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
    "float32": "float",
    "float64": "double",
}

SUPPORTED_FORMAT = 1


def stop(message):
    sys.exit("bindings/c/generate.py: " + message)


def comment(text, indent=""):
    """A comment of the library as the lines of a C comment."""
    return ["%s// %s" % (indent, line) if line else "%s//" % indent for line in text.split("\n")] if text else []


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
        self.enums = {enum["name"]: enum for enum in described["enums"]}
        self.structs = {struct["name"]: struct for struct in described["structs"]}
        self.classes = {entry["name"]: entry for entry in described["classes"]}
        self.callbacks = {callback["cName"]: callback for callback in described["callbacks"]}
        self.runtime = described["runtime"]
        self.error = self.runtime["error"]
        self.codes = {code["name"]: code["cName"] for code in self.error["codes"]}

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

    def field_type(self, described, where):
        kind = described["kind"]
        if kind in NUMBERS:
            return NUMBERS[kind]
        if kind == "enum":
            return self.enums[described["name"]]["cName"]
        if kind == "struct":
            return self.structs[described["name"]]["cName"]
        stop("%s: a field of the kind '%s' has no form in C here" % (where, kind))

    def signature(self, name, c):
        parameters = ", ".join(self.declare(p["type"], p["name"]) for p in c["parameters"]) or "void"
        return "%s(%s)" % (self.declare(c["returns"], name), parameters)

    @staticmethod
    def declare(type_text, name):
        """`PUView *` + `self` -> `PUView *self`."""
        return type_text + name if type_text.endswith("*") else "%s %s" % (type_text, name)

    def operations(self, entry):
        """Every operation of a class with the kind of its call."""
        for operation in entry["constructors"]:
            yield operation, "constructor"
        for found in entry["properties"]:
            yield found["getter"], "method"
            if found["setter"]:
                yield found["setter"], "method"
        for operation in entry["methods"]:
            yield operation, "static" if operation["static"] else "method"

    # ---------------------------------------------------------------- the header

    def header(self):
        d, prefix, macro, api = self.d, self.prefix, self.macro, self.api
        string, error = self.runtime["string"]["cName"], self.error["cName"]
        functions = self.runtime["functions"]
        guard = "%s_H" % self.abi["module"].upper()
        objects = [entry for entry in d["classes"] if entry["kind"] == "object"]
        values = [entry for entry in d["classes"] if entry["kind"] == "value"]
        an_object = objects[0] if objects else None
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
                add("//   A reference to a class is a reference to its base classes (%s_%s_as_%s);" % (prefix, self.word(first), self.word(self.classes[first["base"]])))
                add("//   passed as a class the object is not, it is an error of the call.")
        if values:
            add("// - A value of the library (%s *) is a copy the caller owns: released once by the" % values[0]["cName"])
            add("//   release function of its type, passed to a function it stays the caller's.")
        add("// - A string goes in as UTF-8 bytes with their count, no terminating zero needed, and comes")
        add("//   out as a %s the caller releases (%s)." % (string, functions["stringRelease"]["cName"]))
        add("// - A callback is a function with a context. One the library keeps has `release`: called once")
        add("//   when the library lets the callback go — replaced, removed, or with the object that held")
        add("//   it, whether `invoke` was ever called or not, and also when the call that passed it failed.")
        add("//   A callback without `release` is called before the function returns, or not at all. A")
        add("//   callback whose `invoke` is null is no callback.")
        add("// - A call that fails does nothing more and returns zero: no object, an empty string, a zeroed")
        add("//   structure. The first failure of a thread is kept until %s reads it." % functions["errorTake"]["cName"])
        add("//   No exception of the library leaves a function.")
        add("// - Everything is called on the thread that runs the interface.")
        add("")
        add("#ifndef %s" % guard)
        add("#define %s" % guard)
        add("")
        add("#include <stdbool.h>")
        add("#include <stddef.h>")
        add("#include <stdint.h>")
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
        add("// when the call failed.")
        add("typedef struct %s {" % string)
        add("    const char *bytes;")
        add("    size_t length;")
        add("} %s;" % string)
        add("%s %s;" % (api, self.signature(functions["stringRelease"]["cName"], functions["stringRelease"]["c"])))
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

        if d["structs"]:
            add("")
            add("/* ------------------------------ Structures ------------------------------ */")
        for struct in d["structs"]:
            add("")
            out.extend(comment(struct["doc"]))
            add("typedef struct %s {" % struct["cName"])
            for field in struct["fields"]:
                out.extend(comment(field["doc"], "    "))
                add("    %s %s;" % (self.field_type(field["type"], struct["name"] + "." + field["name"]), field["name"]))
            add("} %s;" % struct["cName"])
            add("// A %s as the library makes it when nothing is said." % struct["cName"])
            add("%s %s %s(void);" % (api, struct["cName"], struct["default"]))

        if d["classes"]:
            add("")
            add("/* ------------------------------ References ------------------------------ */")
            add("")
        for entry in d["classes"]:
            add("typedef struct %s %s;" % (entry["cName"], entry["cName"]))

        if d["callbacks"]:
            add("")
            add("/* ------------------------------ Callbacks ------------------------------ */")
        for callback in d["callbacks"]:
            add("")
            if callback["lifetime"] == "retained":
                add("// Kept by the library: `release` is called once when it lets the callback go.")
            else:
                add("// Called before the function it is passed to returns, or not at all.")
            add("typedef struct %s {" % callback["cName"])
            add("    void *context;")
            parameters = ", ".join(self.declare(p["type"], p["name"]) for p in callback["c"]["parameters"])
            add("    void (*invoke)(%s);" % parameters)
            if callback["lifetime"] == "retained":
                add("    void (*release)(void *context);")
            add("} %s;" % callback["cName"])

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
            elif entry["kind"] == "value":
                add("// One more copy of the value, for the caller.")
                add("%s %s *%s(const %s *self);" % (api, c_name, lifetime["copy"], c_name))
                add("// The copy is no more. Null is nothing to release.")
                add("%s void %s(%s *self);" % (api, lifetime["release"], c_name))
            for ancestor in self.ancestors(entry["name"]) if entry["kind"] == "object" else []:
                name = "%s_%s_as_%s" % (prefix, self.word(entry), self.word(ancestor))
                add("static inline %s *%s(%s *self) {" % (ancestor["cName"], name, c_name))
                add("    return (%s *)self;" % ancestor["cName"])
                add("}")
            for constant in entry["constants"]:
                out.extend(comment(constant["doc"]))
                add("%s %s *%s(void);" % (api, c_name, constant["cName"]))
            for operation, _ in self.operations(entry):
                out.extend(comment(operation["doc"]))
                for unavailable in operation.get("unavailableIn", []):
                    add("// Not for a %s: the call fails with %s." % (unavailable, self.codes["Unavailable"]))
                add("%s %s;" % (api, self.signature(operation["cName"], operation["c"])))

        if d["functions"]:
            add("")
            add("/* ------------------------------ Functions ------------------------------ */")
            add("")
        for operation in d["functions"]:
            out.extend(comment(operation["doc"]))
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

    def cpp_callback_parameter(self, described, where):
        """The type a parameter of a callback has in the function the library calls."""
        kind = described["kind"]
        if kind in NUMBERS:
            return NUMBERS[kind]
        if kind == "string":
            return "const std::string &"
        if kind == "enum":
            return self.enums[described["name"]]["cpp"]
        if kind == "struct":
            return "const %s &" % self.structs[described["name"]]["cpp"]
        if kind == "object" and described.get("cpp") == "reference":
            return "%s &" % self.classes[described["class"]]["cpp"]
        if kind == "value":
            return "const %s &" % self.classes[described["class"]]["cpp"]
        stop("%s: a parameter of the kind '%s' is not passed to a callback" % (where, kind))

    def from_c(self, described, name, where):
        """The expression that makes the argument of the library from what the caller passed."""
        kind = described["kind"]
        if kind in NUMBERS:
            return name
        if kind == "string":
            return "CPandaUI::text(%s, %s_length, \"%s\")" % (name, name, name)
        if kind == "enum":
            return "CPandaUI::as%s(%s, \"%s\")" % (described["name"], name, name)
        if kind == "struct":
            return "CPandaUI::fromC(%s)" % name
        if kind == "object":
            entry = self.classes[described["class"]]
            form = {"shared": "shared", "reference": "object", "pointer": "objectIfAny"}.get(described.get("cpp"))
            if not form:
                stop("%s: an object passed as '%s' has no form in the adapter" % (where, described.get("cpp")))
            return "CPandaUI::%s<%s, %s>(%s, \"%s\", \"%s\")" % (form, entry["cpp"], self.root(entry["name"])["cpp"], name, name, entry["name"])
        if kind == "value":
            return "CPandaUI::value<%s>(%s, \"%s\")" % (self.classes[described["class"]]["cpp"], name, name)
        if kind == "callback":
            return "std::move(%s_)" % name
        stop("%s: a parameter of the kind '%s' has no form in the adapter" % (where, kind))

    def to_c(self, described, expression, where):
        """The statement that returns what the library gave, in the form of C."""
        kind = described["kind"]
        if kind == "void":
            return "%s;" % expression
        if kind in NUMBERS:
            return "return %s;" % expression
        if kind == "string":
            return "return CPandaUI::string(%s);" % expression
        if kind == "enum":
            return "return static_cast<%s>(%s);" % (self.enums[described["name"]]["cName"], expression)
        if kind == "struct":
            return "return CPandaUI::toC(%s);" % expression
        if kind == "object":
            entry = self.classes[described["class"]]
            form = {"shared": "given", "pointer": "givenIfAny"}.get(described.get("cpp"))
            if not form:
                stop("%s: an object returned as '%s' has no form in the adapter" % (where, described.get("cpp")))
            return "return CPandaUI::%s<%s, %s>(%s);" % (form, entry["cName"], self.root(entry["name"])["cpp"], expression)
        if kind == "value":
            entry = self.classes[described["class"]]
            return "return CPandaUI::copied<%s, %s>(%s);" % (entry["cName"], entry["cpp"], expression)
        stop("%s: a result of the kind '%s' has no form in the adapter" % (where, kind))

    def function(self, out, c_name, c, body):
        """One function of the C ABI: its body inside the catch no exception gets through."""
        out.append("%s {" % self.signature(c_name, c))
        out.append("    try {")
        out.extend("        " + line for line in body)
        out.append("    } catch (...) {")
        out.append("        CPandaUI::failed(\"%s\");" % c_name)
        out.append("    }")
        if c["returns"] != "void":
            out.append("    return {};")
        out.append("}")
        out.append("")

    def call(self, out, operation, kind, owner):
        where = operation["cName"]
        body = []
        # A callback the library keeps is taken first: whatever stops the call, it is released.
        for parameter in operation["parameters"]:
            if parameter["type"]["kind"] == "callback":
                callback = self.callbacks[parameter["type"]["name"]]
                c_name = self.c_parameter_name(operation, parameter)
                body.append("auto %s_ = CPandaUI::%s(%s);" % (c_name, self.converter(callback), c_name))
        arguments = ", ".join(self.from_c(p["type"], self.c_parameter_name(operation, p), where) for p in operation["parameters"])
        if kind == "constructor":
            if owner["kind"] == "object":
                root = self.root(owner["name"])
                body.append("return CPandaUI::given<%s, %s>(std::make_shared<%s>(%s));" % (owner["cName"], root["cpp"], owner["cpp"], arguments))
            else:
                body.append("return CPandaUI::copied<%s, %s>(%s(%s));" % (owner["cName"], owner["cpp"], owner["cpp"], arguments))
        elif kind == "method":
            if owner["kind"] == "object":
                body.append("%s &self_ = CPandaUI::object<%s, %s>(self, \"self\", \"%s\");" % (owner["cpp"], owner["cpp"], self.root(owner["name"])["cpp"], owner["name"]))
            elif operation["const"]:
                body.append("const %s &self_ = CPandaUI::value<%s>(self, \"self\");" % (owner["cpp"], owner["cpp"]))
            else:
                body.append("%s &self_ = CPandaUI::mutableValue<%s>(self, \"self\");" % (owner["cpp"], owner["cpp"]))
            for unavailable in operation.get("unavailableIn", []):
                entry = self.classes[unavailable]
                body.append("if (dynamic_cast<const %s *>(&self_) != nullptr) {" % entry["cpp"])
                body.append("    throw CPandaUI::Failure {%s, \"a %s does not have %s of %s\"};" % (self.codes["Unavailable"], entry["name"], operation["cpp"]["name"], owner["name"]))
                body.append("}")
            body.append(self.to_c(operation["returns"], "self_.%s(%s)" % (operation["cpp"]["name"], arguments), where))
        elif kind == "static":
            body.append(self.to_c(operation["returns"], "%s::%s(%s)" % (owner["cpp"], operation["cpp"]["name"], arguments), where))
        else:
            body.append(self.to_c(operation["returns"], "%s::%s(%s)" % (self.d["namespace"], operation["cpp"]["name"], arguments), where))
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

    def source(self):
        d, prefix = self.d, self.prefix
        functions = self.runtime["functions"]
        out = []
        add = out.append
        add("// The adapter of the C ABI of %s: every function of %s written over the library." % (d["library"], self.abi["header"]))
        add("// Written by bindings/c/generate.py from the description of the API; not edited by hand.")
        add("")
        add("#include \"%s\"" % self.abi["header"])
        add("")
        add("#include \"Runtime.hpp\"")
        add("")
        headers = list(d["headers"])
        for entry in d["enums"] + d["structs"] + d["classes"]:
            if entry["header"] and entry["header"] not in headers:
                headers.append(entry["header"])
        for header in headers:
            add("#include \"%s\"" % header)
        add("")
        add("#include <cstdint>")
        add("#include <functional>")
        add("#include <memory>")
        add("#include <string>")
        add("#include <utility>")
        add("")
        add("namespace CPandaUI {")
        add("")
        add("namespace {")
        add("")

        for enum in d["enums"]:
            add("[[maybe_unused]] %s as%s(%s value, const char *name) {" % (enum["cpp"], enum["name"], enum["cName"]))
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

        for struct in d["structs"]:
            add("[[maybe_unused]] %s fromC(const %s &value) {" % (struct["cpp"], struct["cName"]))
            add("    %s result;" % struct["cpp"])
            for field in struct["fields"]:
                kind = field["type"]["kind"]
                if kind in NUMBERS:
                    add("    result.%s = value.%s;" % (field["name"], field["name"]))
                elif kind == "enum":
                    add("    result.%s = as%s(value.%s, \"%s\");" % (field["name"], field["type"]["name"], field["name"], field["name"]))
                elif kind == "struct":
                    add("    result.%s = fromC(value.%s);" % (field["name"], field["name"]))
                else:
                    stop("%s.%s: a field of the kind '%s' has no form in the adapter" % (struct["name"], field["name"], kind))
            add("    return result;")
            add("}")
            add("")
            add("[[maybe_unused]] %s toC(const %s &value) {" % (struct["cName"], struct["cpp"]))
            add("    %s result;" % struct["cName"])
            for field in struct["fields"]:
                kind = field["type"]["kind"]
                if kind in NUMBERS:
                    add("    result.%s = value.%s;" % (field["name"], field["name"]))
                elif kind == "enum":
                    add("    result.%s = static_cast<%s>(value.%s);" % (field["name"], self.enums[field["type"]["name"]]["cName"], field["name"]))
                else:
                    add("    result.%s = toC(value.%s);" % (field["name"], field["name"]))
            add("    return result;")
            add("}")
            add("")

        for callback in d["callbacks"]:
            where = callback["cName"]
            types = [self.cpp_callback_parameter(p["type"], where) for p in callback["parameters"]]
            names = [p["name"] for p in callback["parameters"]]
            function_type = "std::function<void(%s)>" % ", ".join(types)
            declared = ", ".join(self.declare(t, n) for t, n in zip(types, names))
            retained = callback["lifetime"] == "retained"
            add("[[maybe_unused]] %s %s(%s callback) {" % (function_type, self.converter(callback), callback["cName"]))
            if retained:
                add("    std::shared_ptr<Kept> kept = keep(callback.context, callback.release);")
            add("    if (callback.invoke == nullptr) {")
            add("        return nullptr;")
            add("    }")
            capture = "kept, invoke = callback.invoke" if retained else "callback"
            add("    return [%s](%s) {" % (capture, declared))
            arguments = ["kept->context" if retained else "callback.context"]
            for parameter in callback["parameters"]:
                kind, name = parameter["type"]["kind"], parameter["name"]
                if kind in NUMBERS:
                    arguments.append(name)
                elif kind == "string":
                    arguments.extend(["%s.data()" % name, "%s.size()" % name])
                elif kind == "enum":
                    arguments.append("static_cast<%s>(%s)" % (self.enums[parameter["type"]["name"]]["cName"], name))
                elif kind == "struct":
                    arguments.append("toC(%s)" % name)
                elif kind == "object":
                    entry = self.classes[parameter["type"]["class"]]
                    add("        Lent<%s> %sLent(%s);" % (self.root(entry["name"])["cpp"], name, name))
                    arguments.append("%sLent.as<%s>()" % (name, entry["cName"]))
                else:
                    entry = self.classes[parameter["type"]["class"]]
                    arguments.append("reinterpret_cast<const %s *>(&%s)" % (entry["cName"], name))
            add("        %s(%s);" % ("invoke" if retained else "callback.invoke", ", ".join(arguments)))
            add("    };")
            add("}")
            add("")

        add("} // namespace")
        add("")
        add("} // namespace CPandaUI")
        add("")
        add("extern \"C\" {")
        add("")
        add("%s {" % self.signature(functions["abiVersion"]["cName"], functions["abiVersion"]["c"]))
        add("    return %s_ABI_VERSION;" % self.macro)
        add("}")
        add("")
        add("%s {" % self.signature(functions["apiSignature"]["cName"], functions["apiSignature"]["c"]))
        add("    return %s_API_SIGNATURE;" % self.macro)
        add("}")
        add("")

        for struct in d["structs"]:
            self.function(out, struct["default"], {"returns": struct["cName"], "parameters": []}, ["return CPandaUI::toC(%s());" % struct["cpp"]])

        objects = [entry for entry in d["classes"] if entry["kind"] == "object"]
        for entry in d["classes"]:
            c_name, cpp, lifetime = entry["cName"], entry["cpp"], entry.get("lifetime", {})
            pointer, constant = c_name + " *", "const " + c_name + " *"
            if entry["kind"] == "object" and lifetime:
                self.function(out, lifetime["retain"], {"returns": pointer, "parameters": [{"type": constant, "name": "self"}]}, [
                    "return CPandaUI::given<%s, %s>(CPandaUI::boxOf<%s>(self, \"self\").object);" % (c_name, cpp, cpp),
                ])
                self.function(out, lifetime["release"], {"returns": "void", "parameters": [{"type": pointer, "name": "self"}]}, [
                    "delete reinterpret_cast<CPandaUI::Box<%s> *>(self);" % cpp,
                ])
                body = ["%s &self_ = CPandaUI::object<%s, %s>(self, \"self\", \"%s\");" % (cpp, cpp, cpp, entry["name"])]
                # The classes derived from this one, the farthest first: an object is of the first it is of.
                for derived in reversed(objects):
                    if derived is not entry and self.root(derived["name"]) is entry:
                        body.append("if (dynamic_cast<const %s *>(&self_) != nullptr) {" % derived["cpp"])
                        body.append("    return \"%s\";" % derived["name"])
                        body.append("}")
                body.append("return \"%s\";" % entry["name"])
                self.function(out, lifetime["className"], {"returns": "const char *", "parameters": [{"type": constant, "name": "self"}]}, body)
                self.function(out, lifetime["identity"], {"returns": "uint64_t", "parameters": [{"type": constant, "name": "self"}]}, [
                    "return static_cast<uint64_t>(reinterpret_cast<uintptr_t>(&CPandaUI::object<%s, %s>(self, \"self\", \"%s\")));" % (cpp, cpp, entry["name"]),
                ])
            elif entry["kind"] == "value":
                self.function(out, lifetime["copy"], {"returns": pointer, "parameters": [{"type": constant, "name": "self"}]}, [
                    "return CPandaUI::copied<%s, %s>(CPandaUI::value<%s>(self, \"self\"));" % (c_name, cpp, cpp),
                ])
                self.function(out, lifetime["release"], {"returns": "void", "parameters": [{"type": pointer, "name": "self"}]}, [
                    "delete reinterpret_cast<%s *>(self);" % cpp,
                ])
            for constant_value in entry["constants"]:
                self.function(out, constant_value["cName"], {"returns": pointer, "parameters": []}, [
                    "return CPandaUI::copied<%s, %s>(%s::%s);" % (c_name, cpp, cpp, constant_value["cpp"]["name"]),
                ])
            for operation, kind in self.operations(entry):
                self.call(out, operation, kind, entry)

        for operation in d["functions"]:
            self.call(out, operation, "function", None)

        add("}")
        return "\n".join(out) + "\n"

    def modulemap(self):
        return "module %s {\n    header \"%s\"\n    export *\n}\n" % (self.abi["module"], os.path.basename(self.abi["header"]))


def write(path, text):
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    with open(path, "w", encoding="utf-8", newline="\n") as file:
        file.write(text)


def main():
    parser = argparse.ArgumentParser(description="Writes the C header and the adapter of a library from the description of its API.")
    parser.add_argument("--description", required=True, help="the description of the API (.api.json)")
    parser.add_argument("--header", help="the C header to write")
    parser.add_argument("--source", help="the adapter to write (.cpp)")
    parser.add_argument("--modulemap", help="the module map to write next to the header")
    arguments = parser.parse_args()

    with open(arguments.description, encoding="utf-8") as file:
        generator = Generator(json.load(file))
    if arguments.header:
        write(arguments.header, generator.header())
    if arguments.source:
        write(arguments.source, generator.source())
    if arguments.modulemap:
        write(arguments.modulemap, generator.modulemap())


if __name__ == "__main__":
    main()
