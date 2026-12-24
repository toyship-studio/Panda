#!/usr/bin/env python3
"""Checks the bindings of PandaUI: what no window shows.

    python3 bindings/check.py [--work <folder>] [--only <check>...] [--cmake-argument <argument>...]

Builds the library in its modes in a folder of its own (a temporary one unless --work names it)
and holds what the bindings promise:

    modes       the default build asks for no tool of the bindings; the build of the C ABI alone
                and the build with Swift agree on the description of the API, on the header and
                on the functions the library has, and those are the functions the description
                and the header name; the description is the same text when it is made again;
                a build from a ready description asks for no Clang
    header      the header is C: it passes a C compiler as C99 and C11, and a C++ one
    client      a client in another language (Python, ctypes) on the shared library: a label,
                its text in Cyrillic written and read back, the release; what a caller must not
                do is an error of the call; a reference asked for its class; a view made from
                a table of methods — a method of the table called with its `self` and the view,
                one left null answered by View itself, `release` called once with the view; a
                button with the methods of a table over the ones of its class, and no other
                object with them, whatever stopped the call; a button and a view made for peers
                (objects of the caller that own them) — the peer held once while the library
                holds the object, named by what the library gives back, and the one that lets
                the object go
    generator   the generator of Swift alone, on the description the build of the C ABI saved
    rust        the build with Rust makes the same description and header and the crate the
                generator of Rust writes alone; a program in Rust on the shared library: a text
                in Cyrillic written and read back, an object asked for its class, a closure
                released when it is replaced and with its button, a button with the methods of
                a structure that goes with it, a refused call that panics with the words of the
                library
    property    two methods of a new float property added to a header reach Swift by a rebuild
    diagnostic  a signature without a rule stops the build with the name of the method and the
                reason; left out in the rules with a reason, it is listed in the description;
                nothing of the library is left out in silence: a header the rules do not name, a
                class nothing exports and a template each stop the build until the rules say
                what they are, and a type left out takes the members written with it
    screen      the screen of examples/hello-swift in a window: the press, the middle of the
                turn, its completion, and a window closed in the middle of a turn

What compiles Swift (property, screen) runs where swiftc is found and is reported as skipped
elsewhere; the build with Swift of `modes` is there the build of the Swift sources alone
(PANDAUI_SWIFT_MODULE=OFF). What compiles Rust (rust) runs where cargo is found and is reported
as skipped elsewhere. `screen` opens a window: a machine without a screen gives it a virtual one. Inside the engine repository GLM, Yoga and GLFW
are taken from its Vendor folder; elsewhere they are fetched by the build, or named with
--cmake-argument. Needs CMake, a C and C++ compiler, Clang and — for the Swift module — swiftc,
for the Rust crate — cargo.
"""

import argparse
import ctypes
import json
import os
import platform
import re
import shutil
import subprocess
import sys
import tempfile
import time

BINDINGS = os.path.dirname(os.path.abspath(__file__))
PANDAUI = os.path.dirname(BINDINGS)
SWIFT = shutil.which("swiftc") is not None
# cargo of the PATH, of rustup in the home folder, or of the rustup Homebrew keeps out of the PATH.
CARGO = shutil.which("cargo") or next(
    (path for path in (os.path.join(os.path.expanduser("~"), ".cargo", "bin", "cargo" + (".exe" if os.name == "nt" else "")),
                       "/opt/homebrew/opt/rustup/bin/cargo", "/usr/local/opt/rustup/bin/cargo")
     if os.path.exists(path)), None)
CHECKS = ["modes", "header", "client", "generator", "rust", "property", "diagnostic", "screen"]
NEEDS_SWIFT = {"property", "screen"}


class Failed(Exception):
    pass


def expect(condition, message):
    if not condition:
        raise Failed(message)


def run(command, cwd=None, check=True, env=None):
    """The output of a command, and its exit code when a failure is what is looked at."""
    result = subprocess.run(command, cwd=cwd, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    output = result.stdout.decode("utf-8", errors="replace")
    if check and result.returncode != 0:
        raise Failed("%s\nexit %d:\n%s" % (" ".join(command), result.returncode, output[-6000:]))
    return (output, result.returncode) if not check else output


def read(path):
    with open(path, "rb") as file:
        return file.read()


def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as file:
        file.write(text)


class Trees:
    """The build trees of the checks: each is configured and built once."""

    def __init__(self, work, arguments, jobs):
        self.work = work
        self.jobs = jobs
        self.arguments = ["-DCMAKE_BUILD_TYPE=Release", "-DPANDAUI_BUILD_EXAMPLES=OFF", "-DPANDAUI_BUILD_GALLERY=OFF", "-Wno-dev"]
        vendor = os.path.join(os.path.dirname(PANDAUI), "Vendor")
        if all(os.path.isdir(os.path.join(vendor, name)) for name in ("glm", "yoga", "glfw")):
            self.arguments += [
                "-DFETCHCONTENT_SOURCE_DIR_GLM=" + os.path.join(vendor, "glm"),
                "-DFETCHCONTENT_SOURCE_DIR_YOGA=" + os.path.join(vendor, "yoga"),
                "-DFETCHCONTENT_SOURCE_DIR_GLFW=" + os.path.join(vendor, "glfw"),
                "-DFETCHCONTENT_FULLY_DISCONNECTED=ON",
            ]
        self.arguments += arguments
        self.built = {}
        self.configured = {}

    def path(self, name):
        return os.path.join(self.work, name)

    def configure(self, name, arguments, source=PANDAUI):
        tree = self.path(name)
        # A folder given with --work may hold the tree of an earlier run: what that run was
        # configured with is not carried over, what it compiled is.
        cache = os.path.join(tree, "CMakeCache.txt")
        if os.path.exists(cache):
            os.remove(cache)
        self.configured[name] = run(["cmake", "-S", source, "-B", tree] + self.arguments + arguments)
        return tree

    def build(self, tree, check=True):
        return run(["cmake", "--build", tree, "--parallel", str(self.jobs)], check=check)

    def tree(self, name):
        """A tree of the library itself, by the mode it is built in."""
        if name not in self.built:
            modes = {
                "cpp": ["-DPANDAUI_BUILD_BACKENDS=OFF"],
                "c": ["-DPANDAUI_BUILD_BACKENDS=OFF", "-DPANDAUI_BINDINGS=c"],
                "shared": ["-DPANDAUI_BUILD_BACKENDS=OFF", "-DPANDAUI_BINDINGS=c", "-DPANDAUI_BINDINGS_SHARED=ON"],
                # Where swiftc builds the module, the screen of the example is built on it;
                # elsewhere the build with Swift is the build of the sources of the module.
                "swift": ["-DPANDAUI_BUILD_BACKENDS=ON", "-DPANDAUI_BINDINGS=swift"] if SWIFT else
                         ["-DPANDAUI_BUILD_BACKENDS=OFF", "-DPANDAUI_BINDINGS=swift", "-DPANDAUI_SWIFT_MODULE=OFF"],
                "ready": ["-DPANDAUI_BUILD_BACKENDS=OFF", "-DPANDAUI_BINDINGS=c",
                          "-DPANDAUI_API_DESCRIPTION=" + description_of(self.path("c"))],
                # The crate, and the shared library a program in Rust is linked with here.
                "rust": ["-DPANDAUI_BUILD_BACKENDS=OFF", "-DPANDAUI_BINDINGS=rust", "-DPANDAUI_BINDINGS_SHARED=ON"]
                        + (["-DPANDAUI_CARGO=" + CARGO] if CARGO else []),
            }
            tree = self.configure(name, modes[name])
            self.build(tree)
            self.built[name] = tree
        return self.built[name]


def description_of(tree):
    return os.path.join(tree, "bindings", "PandaUI.api.json")


def header_of(tree):
    return os.path.join(tree, "bindings", "c", "generated", "include", "CPandaUI", "CPandaUI.h")


def swift_source_of(tree):
    return os.path.join(tree, "bindings", "swift", "generated", "PandaUI.swift")


def rust_crate_of(tree):
    return os.path.join(tree, "bindings", "rust", "pandaui")


def library_of(tree, shared=False):
    if shared:
        name = {"Darwin": "libCPandaUI.dylib", "Windows": "CPandaUI.dll"}.get(platform.system(), "libCPandaUI.so")
    else:
        name = "CPandaUI.lib" if platform.system() == "Windows" else "libCPandaUI.a"
    return os.path.join(tree, "bindings", "c", name)


def described_functions(description):
    """Every function of the C ABI the description names."""
    names = [function["cName"] for function in description["runtime"]["functions"].values()]
    names += [struct["default"] for struct in description["structs"]]
    for described in description["structs"] + description["classes"]:
        names += list(described.get("lifetime", {}).values())  # of the root of a hierarchy: one reference for its classes
        names += [constant["cName"] for constant in described["constants"]]
        names += [operation["cName"] for operation in described["constructors"] + described["methods"]]
        for described_property in described["properties"]:
            names.append(described_property["getter"]["cName"])
            if described_property["setter"]:
                names.append(described_property["setter"]["cName"])
        if "cast" in described:  # a reference to the root of the hierarchy asked for this class
            names.append(described["cast"]["cName"])
    for protocol in description["protocols"]:
        # A class a caller derives from: made from the table, or of a class derived from it with the
        # table over it, asked for the caller's object, and each method of the class itself, for the
        # caller's to call.
        names += [protocol[function] for function in ("create", "begin", "self") if function in protocol]
        # An object of the caller that owns an object of the class: begun, asked for, let go.
        names += list(protocol.get("peer", {}).values())
        names += [method["base"]["cName"] for method in protocol["methods"] if "base" in method]
    for namespace in description["namespaces"]:
        names += [entry["cName"] for entry in namespace["constants"] + namespace["functions"]]
    names += [entry["cName"] for entry in description["constants"] + description["functions"]]
    return names


def declared_functions(header):
    return re.findall(r"^PANDAUI_C_API [^;(]*?\b(\w+)\(", header, re.MULTILINE)


def exported_functions(library, prefix):
    names = set()
    for line in run(["nm", "-g", library]).splitlines():
        parts = line.split()
        if len(parts) >= 3 and parts[-2] in ("T", "t"):
            name = parts[-1][1:] if platform.system() == "Darwin" else parts[-1]
            if name.startswith(prefix + "_"):
                names.add(name)
    return names


# ---- The checks


def check_modes(trees):
    cpp = trees.tree("cpp")
    cache = read(os.path.join(cpp, "CMakeCache.txt")).decode("utf-8", errors="replace")
    for word in ("Python", "PANDAUI_BINDINGS_CLANG", "PANDAUI_SWIFTC", "PANDAUI_CARGO", "PANDAUI_API_DESCRIPTION"):
        expect(word not in cache, "the default build knows of %s (CMakeCache.txt)" % word)
    for word in ("Python", "swift", "Swift", "clang++", "cargo", "Rust"):
        expect(word not in trees.configured["cpp"], "the default build said something of %s:\n%s" % (word, trees.configured["cpp"]))
    expect(not os.path.exists(os.path.join(cpp, "bindings")), "the default build made a folder of the bindings")
    yield "the default build: no Python, no Clang of the bindings, no Swift, no cargo, nothing of bindings/ built"

    c = trees.tree("c")
    cache = read(os.path.join(c, "CMakeCache.txt")).decode("utf-8", errors="replace")
    expect("PANDAUI_SWIFTC" not in cache and not os.path.exists(os.path.join(c, "bindings", "swift")),
           "the build of the C ABI alone looked for Swift")
    expect("PANDAUI_CARGO" not in cache and not os.path.exists(os.path.join(c, "bindings", "rust")),
           "the build of the C ABI alone looked for Rust")
    description = json.loads(read(description_of(c)))
    prefix = description["abi"]["prefix"]
    described = described_functions(description)
    expect(len(described) == len(set(described)), "the description names a function twice")
    declared = declared_functions(read(header_of(c)).decode("utf-8"))
    exported = exported_functions(library_of(c), prefix)
    expect(set(described) == set(declared), "the header declares other functions than the description names: %s" %
           sorted(set(described) ^ set(declared)))
    expect(set(described) == exported, "the library has other functions than the description names: %s" %
           sorted(set(described) ^ exported))
    yield "the C ABI alone: format %d, ABI %d, %d functions described, declared and exported" % (
        description["format"], description["abi"]["version"], len(described))

    # The same text when it is made again: also when Python orders its sets another way.
    first = read(description_of(c))
    for seed in ("1", "2"):
        os.remove(description_of(c))
        run(["cmake", "--build", c, "--target", "PandaUIApiDescription"], env=dict(os.environ, PYTHONHASHSEED=seed))
        expect(read(description_of(c)) == first, "the description is another text when made again (PYTHONHASHSEED=%s)" % seed)
    trees.build(c)
    yield "the description made twice more: the same bytes"

    swift = trees.tree("swift")
    expect(read(description_of(swift)) == read(description_of(c)), "the two modes made different descriptions")
    expect(read(header_of(swift)) == read(header_of(c)), "the two modes made different headers")
    expect(exported_functions(library_of(swift), prefix) == exported, "the two modes made libraries with different functions")
    expect(os.path.exists(swift_source_of(swift)), "the build with Swift did not write the source of the module")
    if not SWIFT:
        cache = read(os.path.join(swift, "CMakeCache.txt")).decode("utf-8", errors="replace")
        expect("PANDAUI_SWIFTC" not in cache, "the build of the Swift sources alone looked for swiftc")
    yield "the C ABI alone and the build with Swift%s: the same description, header and functions" % (
        "" if SWIFT else " (its sources alone: no swiftc here)")

    # A description that is ready — the one a package carries — is built from as it is.
    ready = trees.tree("ready")
    cache = read(os.path.join(ready, "CMakeCache.txt")).decode("utf-8", errors="replace")
    expect("PANDAUI_BINDINGS_CLANG" not in cache, "the build from a ready description looked for Clang")
    expect(read(header_of(ready)) == read(header_of(c)), "the build from a ready description made another header")
    expect(exported_functions(library_of(ready), prefix) == exported, "the build from a ready description made a library with other functions")
    yield "built from the ready description: no Clang asked for, the same header and functions"


def check_header(trees):
    tree = trees.tree("c")
    include = os.path.dirname(os.path.dirname(header_of(tree)))
    source = os.path.join(trees.path("header"), "header.c")
    write(source, "#include <CPandaUI/CPandaUI.h>\nint main(void) { return (int)pandaui_abi_version() == PANDAUI_ABI_VERSION ? 0 : 1; }\n")
    compiler = os.environ.get("CC") or shutil.which("cc") or "clang"
    for standard in ("c99", "c11"):
        run([compiler, "-std=" + standard, "-pedantic", "-Wall", "-Wextra", "-Wstrict-prototypes", "-Werror",
             "-fsyntax-only", "-I", include, source])
    source = os.path.join(trees.path("header"), "header.cpp")
    write(source, "#include <CPandaUI/CPandaUI.h>\nint main() { return pandaui_abi_version() == PANDAUI_ABI_VERSION ? 0 : 1; }\n")
    compiler = os.environ.get("CXX") or shutil.which("c++") or "clang++"
    run([compiler, "-std=c++17", "-pedantic", "-Wall", "-Wextra", "-Werror", "-fsyntax-only", "-I", include, source])
    yield "CPandaUI.h: C99, C11 and C++17 with -pedantic -Wall -Wextra -Werror"


class PUString(ctypes.Structure):
    _fields_ = [("bytes", ctypes.c_void_p), ("length", ctypes.c_size_t)]


def check_client(trees):
    library = ctypes.CDLL(library_of(trees.tree("shared"), shared=True))
    reference = ctypes.c_void_p
    signatures = {
        "pandaui_abi_version": (ctypes.c_uint32, []),
        "pandaui_api_signature": (ctypes.c_char_p, []),
        "pandaui_error_take": (ctypes.c_int32, [ctypes.POINTER(PUString)]),
        "pandaui_string_release": (None, [PUString]),
        "pandaui_label_create": (reference, []),
        "pandaui_button_create": (reference, []),
        "pandaui_button_create_with_title": (reference, [ctypes.c_char_p, ctypes.c_size_t]),
        "pandaui_label_set_text": (None, [reference, ctypes.c_char_p, ctypes.c_size_t]),
        "pandaui_label_get_text": (PUString, [reference]),
        "pandaui_label_set_letter_spacing": (None, [reference, ctypes.c_float]),
        "pandaui_label_get_letter_spacing": (ctypes.c_float, [reference]),
        "pandaui_label_set_text_alignment": (None, [reference, ctypes.c_int32]),
        "pandaui_view_set_rotation": (None, [reference, ctypes.c_float]),
        "pandaui_view_get_rotation": (ctypes.c_float, [reference]),
        "pandaui_view_class_name": (ctypes.c_char_p, [reference]),
        "pandaui_view_add_subview": (None, [reference, reference]),
        "pandaui_view_release": (None, [reference]),
        "pandaui_view_retain": (reference, [reference]),
        "pandaui_view_identity": (ctypes.c_uint64, [reference]),
        "pandaui_view_as_label": (reference, [reference]),
        "pandaui_view_as_control": (reference, [reference]),
        "pandaui_view_update": (None, [reference, ctypes.c_double]),
        "pandaui_view_can_become_focused": (ctypes.c_bool, [reference]),
        "pandaui_view_methods_self": (ctypes.c_void_p, [reference]),
        "pandaui_view_base_update": (None, [reference, ctypes.c_double]),
        "pandaui_view_base_can_become_focused": (ctypes.c_bool, [reference]),
        "pandaui_control_set_highlighted": (None, [reference, ctypes.c_bool]),
        "pandaui_control_is_highlighted": (ctypes.c_bool, [reference]),
        "pandaui_control_base_set_highlighted": (None, [reference, ctypes.c_bool]),
        "pandaui_view_create": (reference, []),
        "pandaui_view_get_superview": (reference, [reference]),
        "pandaui_view_remove_from_superview": (None, [reference]),
        "pandaui_view_peer_object": (ctypes.c_void_p, [reference]),
        "pandaui_view_peer_destroy": (None, [reference]),
    }
    for name, (result, arguments) in signatures.items():
        function = getattr(library, name)
        function.restype = result
        function.argtypes = arguments

    def taken(string):
        text = ctypes.string_at(string.bytes, string.length).decode("utf-8") if string.bytes else None
        library.pandaui_string_release(string)
        return text

    def error():
        message = PUString()
        code = library.pandaui_error_take(ctypes.byref(message))
        return code, taken(message)

    description = json.loads(read(description_of(trees.tree("shared"))))
    expect(library.pandaui_abi_version() == description["abi"]["version"], "the library answers another version of the ABI")
    expect(library.pandaui_api_signature().decode() == description["abi"]["signature"], "the library answers another signature of the API")

    label = library.pandaui_label_create()
    expect(label, "no label was made")
    expect(library.pandaui_view_class_name(label) == b"Label", "the label is of another class")
    text = "Привет, Панда — ёж №1"
    data = text.encode("utf-8")
    library.pandaui_label_set_text(label, data, len(data))
    back = taken(library.pandaui_label_get_text(label))
    expect(back == text, "the text came back as %r" % back)
    library.pandaui_view_set_rotation(label, 33.5)
    library.pandaui_label_set_letter_spacing(label, 1.25)
    expect(library.pandaui_view_get_rotation(label) == 33.5, "the rotation came back different")
    expect(library.pandaui_label_get_letter_spacing(label) == 1.25, "the letter spacing came back different")
    expect(error() == (0, None), "an error where none was made")
    yield "ctypes: a label, the text %r written and read back (%d bytes), rotation and letterSpacing" % (text, len(data))

    codes = {code["name"]: code["value"] for code in description["runtime"]["error"]["codes"]}
    other = library.pandaui_label_create()
    button = library.pandaui_button_create()
    library.pandaui_label_set_text(None, data, len(data))
    null = error()
    library.pandaui_label_set_text_alignment(label, 77)
    invalid = error()
    library.pandaui_label_set_text(button, data, len(data))
    wrong = error()
    expect(null[0] == codes["NullArgument"], "a null reference: %r" % (null,))
    expect(invalid[0] == codes["InvalidArgument"], "a number that is no case of the enum: %r" % (invalid,))
    expect(wrong[0] == codes["InvalidArgument"], "a button passed as a label: %r" % (wrong,))
    # A tree that would be a circle: the library throws, and the call is an error.
    outer, inner = library.pandaui_view_create(), library.pandaui_view_create()
    library.pandaui_view_add_subview(outer, inner)
    circles = []
    for into, view in ((outer, outer), (inner, outer)):
        library.pandaui_view_add_subview(into, view)
        circles.append(error()[0])
    expect(circles == [codes["Failed"]] * 2, "a view put into itself, and into what it holds: %r" % (circles,))
    library.pandaui_view_release(inner)
    library.pandaui_view_release(outer)
    expect(error() == (0, None), "an error is left after it was taken")
    # A reference asked for its class: the same reference, or none, and no error either way.
    expect(library.pandaui_view_as_label(label) == label, "a label is not a Label when asked")
    expect(library.pandaui_view_as_label(button) is None, "a button is a Label when asked")
    expect(library.pandaui_view_as_control(button) == button, "a button is not a Control when asked")
    expect(error() == (0, None), "a reference asked for its class is an error")

    # A View made from a table of its methods (the class a caller derives from). The table has
    # two of the methods: the others are null, the ones of View itself.
    protocol = next(found for found in description["protocols"] if found.get("class") == "View")
    update_type = ctypes.CFUNCTYPE(None, ctypes.c_void_p, reference, ctypes.c_double)
    focused_type = ctypes.CFUNCTYPE(ctypes.c_bool, ctypes.c_void_p, reference)
    highlighted_type = ctypes.CFUNCTYPE(None, ctypes.c_void_p, reference, ctypes.c_bool)
    release_type = ctypes.CFUNCTYPE(None, ctypes.c_void_p)
    typed = {"update": update_type, "can_become_focused": focused_type, "set_highlighted": highlighted_type}

    class Methods(ctypes.Structure):
        _fields_ = [(method["cName"], typed.get(method["cName"], ctypes.c_void_p)) for method in protocol["methods"]]

    create = getattr(library, protocol["create"])
    create.restype, create.argtypes = reference, [ctypes.POINTER(Methods), ctypes.c_void_p, release_type]
    seen, released, kept = [], [], []

    def update(self, view, delta_time):
        seen.append((self, library.pandaui_view_identity(view), delta_time))
        if not kept:
            kept.append(library.pandaui_view_retain(view))  # what is lent for the call is kept by one more reference

    update_function, focused_function = update_type(update), focused_type(lambda self, view: True)
    release_function = release_type(lambda self: released.append(self))
    made = create(ctypes.byref(Methods(update=update_function, can_become_focused=focused_function)), 0x5EED, release_function)
    plain = create(ctypes.byref(Methods()), 0xBEEF, release_function)
    expect(made and plain and error() == (0, None), "no view was made from a table of methods: %r" % (error(),))
    expect(library.pandaui_view_class_name(made) == b"View", "a view made from its methods is of another class")
    expect(library.pandaui_view_methods_self(made) == 0x5EED, "the view does not give back the `self` it was made with")
    expect(library.pandaui_view_methods_self(label) is None and error() == (0, None), "a label has a `self` of a table")
    library.pandaui_view_update(made, 0.25)
    expect(seen == [(0x5EED, library.pandaui_view_identity(made), 0.25)], "update of the table was called with %r" % (seen,))
    expect(library.pandaui_view_can_become_focused(made) is True, "the method of the table did not answer")
    expect(library.pandaui_view_base_can_become_focused(made) is False, "the method of View itself answered as the table")
    library.pandaui_view_update(plain, 0.5)
    expect(library.pandaui_view_can_become_focused(plain) is False and len(seen) == 1 and error() == (0, None),
           "a method the table leaves null is not the one of View itself")
    library.pandaui_view_base_update(label, 0.5)
    expect(library.pandaui_view_base_can_become_focused(button) is True and error() == (0, None),
           "a method as the class has it, asked of an object of the library, is not the method of the object")
    library.pandaui_control_base_set_highlighted(made, True)
    expect(error()[0] == codes["InvalidArgument"], "a method of a Control as the class has it was called for a View")
    nothing = create(None, 0xDEAD, release_function)
    refused = error()
    expect(nothing is None and refused[0] == codes["NullArgument"] and released == [0xDEAD],
           "a view made from no table: released %r" % (released,))
    library.pandaui_view_release(made)
    library.pandaui_view_release(plain)
    expect(released == [0xDEAD, 0xBEEF], "what a view made from its methods lets go with its last reference: %r" % (released,))
    library.pandaui_view_release(kept[0])
    expect(released == [0xDEAD, 0xBEEF, 0x5EED], "`release` of a view kept by a reference taken in its method: %r" % (released,))

    # The same table over an object of a class derived from View: over the next one the thread
    # makes, and no later one. It has the methods a class derived from View adds as well: a button
    # is a Control.
    lay = getattr(library, protocol["begin"])
    lay.restype, lay.argtypes = None, [ctypes.POINTER(Methods), ctypes.c_void_p, release_type]
    highlights = []

    def highlight(self, control, highlighted):
        highlights.append((self, highlighted))
        library.pandaui_control_base_set_highlighted(control, highlighted)

    highlight_function = highlighted_type(highlight)
    del seen[:], released[:]
    lay(ctypes.byref(Methods(update=update_function, set_highlighted=highlight_function)), 0xACE, release_function)
    sinking = library.pandaui_button_create_with_title(data, len(data))
    after = library.pandaui_button_create()
    expect(sinking and after and error() == (0, None), "no button was made with methods over it: %r" % (error(),))
    expect(library.pandaui_view_class_name(sinking) == b"Button" and library.pandaui_view_methods_self(sinking) == 0xACE
           and library.pandaui_view_peer_object(sinking) is None and library.pandaui_view_methods_self(after) is None,
           "a button with methods over it is not one, or the button made after it has them too")
    library.pandaui_view_update(sinking, 0.25)
    library.pandaui_control_set_highlighted(sinking, True)
    library.pandaui_control_set_highlighted(after, True)
    expect(seen == [(0xACE, library.pandaui_view_identity(sinking), 0.25)] and highlights == [(0xACE, True)]
           and library.pandaui_control_is_highlighted(sinking) is True and error() == (0, None),
           "the methods over a button were called with %r and %r, or its class did not do the rest" % (seen, highlights))
    expect(library.pandaui_view_can_become_focused(sinking) is True, "a method the table leaves null is not the one of the button")
    library.pandaui_view_release(sinking)
    library.pandaui_view_release(after)
    expect(released == [0xACE], "what a button with methods over it lets go with its last reference: %r" % (released,))
    # Whatever stops the call, what the object was to own is let go: no table, a second one before
    # the object of the first was made, a constructor that was given no text.
    table = Methods(update=update_function)
    lay(None, 1, release_function)
    refused_tables = [error()[0]]
    lay(ctypes.byref(table), 2, release_function)
    lay(ctypes.byref(table), 3, release_function)
    refused_tables.append(error()[0])
    expect(released == [0xACE, 1, 3], "a table that was refused let go of %r" % (released,))
    first = library.pandaui_view_create()
    expect(library.pandaui_view_methods_self(first) == 2, "the view made next has not the methods that were begun first")
    library.pandaui_view_release(first)
    lay(ctypes.byref(table), 4, release_function)
    nothing = library.pandaui_button_create_with_title(None, 5)
    refused_tables.append(error()[0])
    plain = library.pandaui_button_create()
    expect(nothing is None and library.pandaui_view_methods_self(plain) is None, "the methods of a button that was not made are over the next one")
    library.pandaui_view_release(plain)
    expect(refused_tables == [codes["NullArgument"], codes["Failed"], codes["NullArgument"]] and released == [0xACE, 1, 3, 2, 4]
           and error() == (0, None), "refused with %r, let go of %r" % (refused_tables, released))

    # An object of the caller that owns an object of the library: its peer. Here the peer is a
    # count this check keeps — what a language with counted objects has in each of them.
    begin, attach = getattr(library, protocol["peer"]["begin"]), getattr(library, protocol["peer"]["attach"])
    hold_type = ctypes.CFUNCTYPE(None, ctypes.c_void_p)
    begin.restype, begin.argtypes = None, []
    attach.restype, attach.argtypes = None, [reference, ctypes.POINTER(Methods), ctypes.c_void_p, hold_type, hold_type]
    held, calls = {0xFACE: 1, 0xF00D: 1}, []

    def hold(peer, by):
        held[peer] += by
        calls.append((peer, by))

    retain_function, let_go_function = hold_type(lambda peer: hold(peer, 1)), hold_type(lambda peer: hold(peer, -1))
    del highlights[:]
    # Outlives the object: it is not copied.
    table = Methods(update=update_function, can_become_focused=focused_function, set_highlighted=highlight_function)
    begin()
    own = library.pandaui_button_create()
    expect(own and library.pandaui_view_peer_object(own) is None and error() == (0, None), "no button was made for a peer: %r" % (error(),))
    attach(own, ctypes.byref(table), 0xFACE, retain_function, let_go_function)
    expect(error() == (0, None), "a button made for a peer was not given it: %r" % (error(),))
    attach(own, None, 0xF00D, retain_function, let_go_function)
    again = error()
    attach(button, None, 0xF00D, retain_function, let_go_function)
    expect(again[0] == codes["InvalidArgument"] and error()[0] == codes["InvalidArgument"],
           "a second peer of a button, or the peer of a button of the library: %r" % (again,))
    expect(library.pandaui_view_class_name(own) == b"Button" and library.pandaui_view_peer_object(own) == 0xFACE
           and library.pandaui_view_methods_self(own) == 0xFACE and library.pandaui_view_peer_object(button) is None,
           "a button made for a peer does not name it, or a button of the library names one")
    after = library.pandaui_button_create()
    expect(library.pandaui_view_peer_object(after) is None and held[0xFACE] == 1, "a peer was given a second object")
    library.pandaui_view_release(after)
    del seen[:]
    library.pandaui_view_update(own, 0.75)
    expect(seen == [(0xFACE, library.pandaui_view_identity(own), 0.75)], "update of the table of a peer was called with %r" % (seen,))
    expect(library.pandaui_view_can_become_focused(own) is True and library.pandaui_view_base_can_become_focused(own) is True,
           "the method of Button itself did not answer for a button of a peer")
    library.pandaui_view_base_update(own, 0.5)
    expect(len(seen) == 1 and error() == (0, None), "the method of the class itself called the one of the table")
    library.pandaui_control_set_highlighted(own, True)
    expect(highlights == [(0xFACE, True)] and library.pandaui_control_is_highlighted(own) is True and error() == (0, None),
           "set_highlighted of the table was called with %r, or its class did not do the rest" % (highlights,))
    library.pandaui_view_release(own)
    expect(error()[0] == codes["InvalidArgument"], "the reference a peer was given was released as one of the caller")
    # What of the library holds the object holds the peer: once, however many hold it.
    parent = library.pandaui_view_create()
    library.pandaui_view_add_subview(parent, own)
    more = library.pandaui_view_retain(own)
    expect(held[0xFACE] == 2 and calls == [(0xFACE, 1)], "a view that took the object holds its peer as %r" % (calls,))
    library.pandaui_view_peer_destroy(own)
    expect(error()[0] == codes["Failed"] and library.pandaui_view_identity(own), "an object the library holds was let go by its peer")
    library.pandaui_view_remove_from_superview(own)
    expect(held[0xFACE] == 2, "the last owner is gone while a reference of the caller holds the object")
    library.pandaui_view_release(more)
    expect(held[0xFACE] == 1 and calls == [(0xFACE, 1), (0xFACE, -1)], "the last owner let the peer go as %r" % (calls,))
    # An object nothing of the library holds is still the one its views name: the peer is held for
    # the reference that names it.
    begin()
    root = library.pandaui_view_create()
    attach(root, None, 0xF00D, retain_function, let_go_function)
    library.pandaui_view_add_subview(root, label)
    above = library.pandaui_view_get_superview(label)
    expect(above and library.pandaui_view_peer_object(above) == 0xF00D and held[0xF00D] == 2
           and library.pandaui_view_identity(above) == library.pandaui_view_identity(root), "the superview of a label is not the view of the peer")
    library.pandaui_view_release(above)
    expect(held[0xF00D] == 1 and library.pandaui_view_can_become_focused(root) is False, "a peer without a table does not answer as View")
    # An object begun twice is reported, and is one object: the next the thread makes, and no later one.
    begin()
    begin()
    twice = error()
    begun, plain = library.pandaui_view_create(), library.pandaui_view_create()
    library.pandaui_view_release(begun)
    expect(twice[0] == codes["Failed"] and error()[0] == codes["InvalidArgument"], "a view begun twice for a peer: %r" % (twice,))
    library.pandaui_view_peer_destroy(begun)
    library.pandaui_view_release(plain)
    expect(error() == (0, None), "a view begun for a peer and never given it was not let go, or the view made after it was begun too")
    library.pandaui_view_remove_from_superview(label)
    library.pandaui_view_peer_destroy(root)
    library.pandaui_view_peer_destroy(own)
    library.pandaui_view_release(parent)
    expect(error() == (0, None) and held == {0xFACE: 1, 0xF00D: 1}, "the objects of two peers were let go with %r, %r" % (error(), held))
    for view in (button, other, label):
        library.pandaui_view_release(view)
    expect(error() == (0, None), "an error is left after the views were released")
    yield "ctypes: three misuses are errors with a message (%s), and the objects are released" % wrong[1]
    yield ("ctypes: a view made from a table of %d methods — `self` and the view given to a method, a null entry answered by "
           "View itself, `release` called once (%s)" % (len(protocol["methods"]), refused[1]))
    yield ("ctypes: a button with the methods of a table over the ones of its class, what a Control adds among them — `self` let go "
           "with it, and at once by each of %d refusals" % len(refused_tables))
    yield ("ctypes: a button and a view made for peers — the table called with the peer, the peer held once while the library "
           "holds the object and named by the superview of a label, the object let go by its peer alone (%s)" % again[1])


def check_generator(trees):
    saved = description_of(trees.tree("c"))
    output = os.path.join(trees.path("generator"), "PandaUI.swift")
    os.makedirs(os.path.dirname(output), exist_ok=True)
    run([sys.executable, os.path.join(BINDINGS, "swift", "generate.py"), "--description", saved, "--output", output],
        env=dict(os.environ, PYTHONDONTWRITEBYTECODE="1"))
    text = read(output).decode("utf-8")
    classes = dict(re.findall(r"^(?:public|open) class (\w+)[^\n]*\n(.*?)^}\n", text, re.MULTILINE | re.DOTALL))
    expect("View" in classes and "Label" in classes, "the generated source has no View or no Label")
    expect(re.search(r"public var rotation: Float \{\s+get \{.*?pandaui_view_get_rotation.*?set \{.*?pandaui_view_set_rotation",
                     classes["View"], re.DOTALL), "View.rotation is not a property that is read and written")
    expect(re.search(r"public var letterSpacing: Float \{\s+get \{.*?pandaui_label_get_letter_spacing.*?set \{.*?pandaui_label_set_letter_spacing",
                     classes["Label"], re.DOTALL), "Label.letterSpacing is not a property that is read and written")
    expect(read(swift_source_of(trees.tree("swift"))) == read(output), "the generator alone wrote another source than the build with Swift")
    yield "the generator of Swift alone on the saved description: View.rotation and Label.letterSpacing are properties"


RUST_PROBE_MANIFEST = """[package]
name = "probe"
version = "0.1.0"
edition = "2021"
publish = false

[dependencies]
pandaui = { path = "%s" }
"""

# The program is linked with the shared library of the C ABI: where it is, is said by the check.
RUST_PROBE_BUILD = """fn main() {
    let directory = std::env::var("PANDAUI_PROBE_LIBRARY_DIRECTORY").expect("the folder of the library");
    println!("cargo:rerun-if-env-changed=PANDAUI_PROBE_LIBRARY_DIRECTORY");
    println!("cargo:rustc-link-search=native={directory}");
    println!("cargo:rustc-link-lib=dylib=CPandaUI");
    if !cfg!(windows) {
        println!("cargo:rustc-link-arg=-Wl,-rpath,{directory}");
    }
}
"""

RUST_PROBE = """use pandaui::*;
use std::cell::Cell;
use std::panic::{catch_unwind, AssertUnwindSafe};
use std::rc::Rc;

fn main() {
    // The panic below is asked for: what it says is printed here, not by the hook.
    std::panic::set_hook(Box::new(|_| {}));

    let label = Label::with_text("Привет, Панда — ёж №1");
    println!("probe: text {}", label.text());
    label.set_rotation(33.5);
    println!("probe: rotation {}", label.rotation());

    let stack = StackView::vertical(4.0);
    stack.add_subview(&label);
    let parent = label.superview().expect("the label is in the stack");
    println!("probe: superview {}, the same object: {}", parent.class_name(), parent.is_same(&stack));
    let view: View = label.clone().into();
    println!("probe: a label: {}, a button: {}", Label::try_from(view.clone()).is_ok(), Button::try_from(view).is_ok());

    let held = Rc::new(Cell::new(0));
    let button = Button::with_title("Press");
    let first = held.clone();
    button.set_on_click(move |_| first.set(first.get() + 1));
    let second = held.clone();
    println!("probe: holders with a closure kept: {}", Rc::strong_count(&held));
    button.set_on_click(move |_| second.set(second.get() + 2));
    println!("probe: holders after it was replaced: {}", Rc::strong_count(&held));
    drop(button);
    println!("probe: holders after the button: {}", Rc::strong_count(&held));

    // A button of one's own: an object of a class of the library with the methods of a structure.
    struct Counted {
        updates: Cell<i32>,
        highlights: Cell<i32>,
        gone: Rc<Cell<i32>>,
    }
    impl ViewMethods for Counted {
        fn update(&self, view: &View, delta_time: f64) {
            self.updates.set(self.updates.get() + 1);
            view.base_update(delta_time);
        }
        fn set_highlighted(&self, control: &Control, highlighted: bool) {
            self.highlights.set(self.highlights.get() + 1);
            control.base_set_highlighted(highlighted);
        }
    }
    let counted = |gone: &Rc<Cell<i32>>| Counted { updates: Cell::new(0), highlights: Cell::new(0), gone: gone.clone() };
    impl Drop for Counted {
        fn drop(&mut self) {
            self.gone.set(self.gone.get() + 1);
        }
    }
    let gone = Rc::new(Cell::new(0));
    let own = View::derived(counted(&gone), || Button::with_title("Own"));
    stack.add_subview(&own);
    own.update(0.5);
    own.set_highlighted(true);
    let told = own.methods::<Counted>().map_or((-1, -1), |counted| (counted.updates.get(), counted.highlights.get()));
    println!("probe: a button of one's own: {}, its title {}, told {:?} time(s)", own.class_name(), own.current_title(), told);
    println!("probe: it is highlighted: {}", own.is_highlighted());
    drop(own);
    println!("probe: gone while a view holds it: {}", gone.get());
    stack.remove_all_subviews();
    println!("probe: gone with its last holder: {}", gone.get());

    let mut ran = 0;
    animate(&Animation::linear(0.2), || ran += 1, None);
    println!("probe: the changes of animate ran {} time(s)", ran);

    let said = |made: std::thread::Result<Button>| match made {
        Ok(_) => String::from("nothing: the call was taken"),
        Err(panic) => match (panic.downcast_ref::<String>(), panic.downcast_ref::<&str>()) {
            (Some(text), _) => text.clone(),
            (_, Some(text)) => text.to_string(),
            _ => String::from("a panic without words"),
        },
    };
    // The button is there already: it was not made by the call that is to make the object. The
    // structure is let go, and no later button has its methods.
    let there = Button::new();
    println!("probe: {}", said(catch_unwind(AssertUnwindSafe(|| View::derived(counted(&gone), || there.clone())))));
    println!("probe: gone: {}, of a later button: {}", gone.get(), Button::new().methods::<Counted>().is_some());
    // And one that is made while another is being made: the library refuses it.
    let refused = said(catch_unwind(AssertUnwindSafe(|| View::derived(counted(&gone), || View::derived(counted(&gone), Button::new)))));
    println!("probe: gone: {}, of a later button: {}", gone.get(), Button::new().methods::<Counted>().is_some());
    println!("probe: refused: {}", refused);
    println!("probe: done");
}
"""

PROBE_SWIFT = """import PandaUI

@MainActor
public func makeProbe() -> View {
    let label = Label(text: "probe")
    label.bindingsProbe = 0.25
    label.bindingsProbe += 0.5
    print("probe: \\(label.bindingsProbe)")
    return label
}
"""

PROBE_CPP = """#include <CPandaUI/CPandaUI.h>

extern "C" PUView *probe_view(void);

int main() {
    PUView *view = probe_view();
    pandaui_view_release(view);
    return 0;
}
"""

PROBE_CMAKE = """include("${PROJECT_SOURCE_DIR}/bindings/swift/PandaUISwift.cmake")
pandaui_add_swift_library(ProbeScreen MODULE_NAME Probe SOURCES Probe.swift ROOT_VIEWS probe_view=makeProbe)
add_executable(Probe Probe.cpp)
target_link_libraries(Probe PRIVATE ProbeScreen)
"""

LABEL_ANCHOR = "    void setText(std::string text);\n"
PROBE_PROPERTY = """    float getBindingsProbe() const {
        return m_bindingsProbe;
    }
    void setBindingsProbe(float probe) {
        m_bindingsProbe = probe;
    }

private:
    float m_bindingsProbe = 0.f;

public:
"""
PROBE_UNSUPPORTED = "    void setBindingsProbePair(std::pair<int, float> pair) {}\n"
# What the completeness of the description is tried with: a header of the library the rules do not
# name, and in an exported header a class with a state of its own, a member written with it and a
# template.
PROBE_HEADER = """#pragma once

namespace PandaUI {
int bindingsProbeOfNewHeader();
}
"""
PROBE_CLASS = """
namespace PandaUI {
class BindingsProbeState {
public:
    explicit BindingsProbeState(int value);
    int value() const;

private:
    int m_value;
};
int bindingsProbeRead(const BindingsProbeState &state);
template<typename T>
T bindingsProbeTwice(T value) {
    return value + value;
}
} // namespace PandaUI
"""


def copy_of_the_library(trees, name):
    """The sources of the library in a folder of the check: its headers are what is changed."""
    copy = trees.path(name)
    shutil.rmtree(copy, ignore_errors=True)
    shutil.copytree(PANDAUI, copy, ignore=shutil.ignore_patterns(".git", "cmake-build-*", "__pycache__", "*.png"))
    return copy


def edit(path, change):
    text = read(path).decode("utf-8")
    changed = change(text)
    expect(changed != text, "nothing was changed in %s" % path)
    # make compares the times of files by the second: what is written within the second of the
    # last build is not newer than what that build made.
    time.sleep(1.1)
    write(path, changed)


def check_property(trees):
    if not SWIFT:
        yield "SKIPPED: no swiftc on this machine"
        return
    copy = copy_of_the_library(trees, "property-sources")
    write(os.path.join(copy, "probe", "Probe.cpp"), PROBE_CPP)
    write(os.path.join(copy, "probe", "CMakeLists.txt"), PROBE_CMAKE)
    write(os.path.join(copy, "probe", "Probe.swift"), PROBE_SWIFT.replace("label.bindingsProbe = 0.25\n    label.bindingsProbe += 0.5\n", "")
          .replace('print("probe: \\(label.bindingsProbe)")', 'print("probe: no property yet")'))
    edit(os.path.join(copy, "CMakeLists.txt"), lambda text: text + "\nadd_subdirectory(probe)\n")
    shutil.rmtree(trees.path("property"), ignore_errors=True)
    tree = trees.configure("property", ["-DPANDAUI_BUILD_BACKENDS=OFF", "-DPANDAUI_BINDINGS=swift"], source=copy)
    trees.build(tree)
    probe = os.path.join(tree, "probe", "Probe")
    expect("probe: no property yet" in run([probe]), "the probe did not run before the change")
    before = json.loads(read(description_of(tree)))["abi"]["signature"]

    # The property is used before it is there: the build stops at the Swift source.
    edit(os.path.join(copy, "probe", "Probe.swift"), lambda text: PROBE_SWIFT)
    output, code = trees.build(tree, check=False)
    expect(code != 0 and "bindingsProbe" in output, "Swift took a property the library does not have:\n" + output[-3000:])

    # Two methods in a header, and a build: nothing else is touched.
    edit(os.path.join(copy, "include", "PandaUI", "Elements", "Label.hpp"),
         lambda text: text.replace(LABEL_ANCHOR, LABEL_ANCHOR + PROBE_PROPERTY, 1))
    trees.build(tree)
    output = run([probe])
    expect("probe: 0.75" in output, "the property was not written and read from Swift: " + output)
    after = json.loads(read(description_of(tree)))["abi"]["signature"]
    expect(after != before, "the signature of the API did not change with the API")
    yield "getBindingsProbe/setBindingsProbe added to Label.hpp, a rebuild, and Swift reads and writes label.bindingsProbe (0.75)"


def check_rust(trees):
    if not CARGO:
        yield "SKIPPED: no cargo on this machine"
        return
    c, rust = trees.tree("c"), trees.tree("rust")
    expect(os.path.exists(rust_crate_of(rust) + ".checked"), "the build with Rust did not compile the crate")
    expect(read(description_of(rust)) == read(description_of(c)), "the build with Rust made another description")
    expect(read(header_of(rust)) == read(header_of(c)), "the build with Rust made another header")
    crate = rust_crate_of(rust)
    for name in ("Cargo.toml", "src/lib.rs", "src/generated.rs", "src/runtime.rs"):
        expect(os.path.exists(os.path.join(crate, name)), "the crate has no %s" % name)
    alone = trees.path("rust-generator")
    os.makedirs(alone, exist_ok=True)
    run([sys.executable, os.path.join(BINDINGS, "rust", "generate.py"), "--description", description_of(c),
         "--output", os.path.join(alone, "generated.rs"), "--runtime", os.path.join(alone, "runtime.rs")],
        env=dict(os.environ, PYTHONDONTWRITEBYTECODE="1"))
    for name in ("generated.rs", "runtime.rs"):
        expect(read(os.path.join(alone, name)) == read(os.path.join(crate, "src", name)),
               "the generator alone wrote another %s than the build with Rust" % name)
    yield "the build with Rust: the same description and header, the crate compiled by cargo, the generator alone writes the same sources"

    probe = trees.path("rust-probe")
    write(os.path.join(probe, "Cargo.toml"), RUST_PROBE_MANIFEST % crate.replace("\\", "/"))
    write(os.path.join(probe, "build.rs"), RUST_PROBE_BUILD)
    write(os.path.join(probe, "src", "main.rs"), RUST_PROBE)
    library = os.path.dirname(library_of(rust, shared=True))
    environment = dict(os.environ, PANDAUI_PROBE_LIBRARY_DIRECTORY=library)
    rustc = os.path.join(os.path.dirname(CARGO), "rustc" + (".exe" if os.name == "nt" else ""))
    if os.path.exists(rustc):
        environment["RUSTC"] = rustc  # the compiler next to cargo, whatever the PATH is
    if os.name == "nt":
        environment["PATH"] = library + os.pathsep + environment.get("PATH", "")
    target = os.path.join(probe, "target")
    run([CARGO, "build", "--quiet", "--offline", "--manifest-path", os.path.join(probe, "Cargo.toml"), "--target-dir", target],
        env=environment)
    program = os.path.join(target, "debug", "probe" + (".exe" if os.name == "nt" else ""))
    lines = [line.strip() for line in run([program], env=environment).splitlines() if line.strip()]
    expected = [
        "probe: text Привет, Панда — ёж №1",
        "probe: rotation 33.5",
        "probe: superview StackView, the same object: true",
        "probe: a label: true, a button: false",
        "probe: holders with a closure kept: 3",
        "probe: holders after it was replaced: 2",
        "probe: holders after the button: 1",
        "probe: a button of one's own: Button, its title Own, told (1, 1) time(s)",
        "probe: it is highlighted: true",
        "probe: gone while a view holds it: 0",
        "probe: gone with its last holder: 1",
        "probe: the changes of animate ran 1 time(s)",
        "probe: PandaUI: `make` gave another object than the first it made",
        "probe: gone: 2, of a later button: false",
        "probe: gone: 4, of a later button: false",
    ]
    expect(lines[:len(expected)] == expected and len(lines) == len(expected) + 2 and lines[-1] == "probe: done",
           "the program said:\n  %s\ninstead of:\n  %s\n  probe: refused: …\n  probe: done" % ("\n  ".join(lines), "\n  ".join(expected)))
    refused = lines[-2]
    expect(refused.startswith("probe: refused: PandaUI: ") and "pandaui_view_begin_with_methods" in refused,
           "a refused call did not panic with the words of the library: " + refused)
    yield ("a program in Rust on the shared library: the text read back, the class of an object, a closure released when replaced and "
           "with its button, a button of one's own told by the library and gone with its last holder")
    yield "a call the library refuses panics with its words (%s)" % refused[len("probe: refused: "):]


def check_diagnostic(trees):
    copy = copy_of_the_library(trees, "diagnostic-sources")
    shutil.rmtree(trees.path("diagnostic"), ignore_errors=True)
    tree = trees.configure("diagnostic", ["-DPANDAUI_BUILD_BACKENDS=OFF", "-DPANDAUI_BINDINGS=c"], source=copy)
    trees.build(tree)
    header = os.path.join(copy, "include", "PandaUI", "Elements", "Label.hpp")
    edit(header, lambda text: text.replace(LABEL_ANCHOR, LABEL_ANCHOR + PROBE_UNSUPPORTED, 1))
    output, code = trees.build(tree, check=False)
    expect(code != 0, "a signature without a rule did not stop the build")
    lines = [line for line in output.splitlines() if "setBindingsProbePair" in line]
    expect(lines and "Label.hpp" in lines[0] and "PandaUI::Label::setBindingsProbePair" in lines[0] and "std::pair" in lines[0]
           and "no rule" in lines[0], "the build stopped without the name of the method and the reason:\n" + output[-3000:])
    yield "a signature without a rule stops the build: " + lines[0].strip()

    # Left out in the rules, with the reason: the build goes on and the description says so.
    reason = "A probe of the check of the bindings."

    def exclude(text):
        rules = json.loads(text)
        rules["exclude"].append({"member": "Label::setBindingsProbePair", "reason": reason})
        return json.dumps(rules, ensure_ascii=False, indent=4) + "\n"

    edit(os.path.join(copy, "bindings", "api", "rules.json"), exclude)
    trees.build(tree)
    excluded = [entry for entry in json.loads(read(description_of(tree)))["excluded"] if "setBindingsProbePair" in entry["member"]]
    expect(len(excluded) == 1 and excluded[0]["reason"] == reason, "the member left out is not listed in the description with its reason")
    yield "left out in the rules with a reason, it is listed in the description: " + excluded[0]["member"]

    # An exclusion that names nothing is a mistake of the rules, not a line that stays for ever.
    edit(header, lambda text: text.replace(PROBE_UNSUPPORTED, "", 1))
    output, code = trees.build(tree, check=False)
    expect(code != 0 and "setBindingsProbePair" in output, "an exclusion of a member that is not there went unnoticed:\n" + output[-2000:])
    yield "an exclusion that names no member stops the build too"

    def rules(change):
        def changed(text):
            rules = json.loads(text)
            change(rules)
            return json.dumps(rules, ensure_ascii=False, indent=4) + "\n"
        edit(os.path.join(copy, "bindings", "api", "rules.json"), changed)

    def stopped(what, *words):
        output, code = trees.build(tree, check=False)
        lines = [line.strip() for line in output.splitlines() if all(word in line for word in words)]
        expect(code != 0 and lines, "%s did not stop the build with its name and the reason:\n%s" % (what, output[-3000:]))
        return lines[0]

    # Nothing of the library is left out in silence. A header the rules do not name:
    rules(lambda rules: rules["exclude"].pop())
    write(os.path.join(copy, "include", "PandaUI", "Core", "BindingsProbe.hpp"), PROBE_HEADER)
    yield "a header the rules do not name stops the build: " + stopped("a new header", "PandaUI/Core/BindingsProbe.hpp", "the rules do not say it")
    rules(lambda rules: rules["exclude"].append({"header": "PandaUI/Core/BindingsProbe.hpp", "reason": reason}))
    trees.build(tree)

    # A class nothing exports, and a template, in a header that is exported:
    edit(header, lambda text: text + PROBE_CLASS)
    said = stopped("a class nothing exports", "PandaUI::BindingsProbeState", "nothing exports it")
    stopped("a template", "PandaUI::bindingsProbeTwice", "a template has no form outside C++")
    yield "a class nothing exports and a template stop the build: " + said[:150]
    rules(lambda rules: rules["exclude"].extend([
        {"type": "BindingsProbeState", "reason": reason},
        {"member": "bindingsProbeTwice", "reason": reason},
    ]))
    trees.build(tree)
    excluded = {entry["member"]: entry["reason"] for entry in json.loads(read(description_of(tree)))["excluded"]}
    # A function is listed with its parameters, a template too: its overloads are told apart.
    for name in ("PandaUI/Core/BindingsProbe.hpp", "PandaUI::BindingsProbeState", "PandaUI::bindingsProbeTwice(T)"):
        expect(excluded.get(name) == reason, "%s is left out by the rules and the description does not list it" % name)
    with_type = [name for name in excluded if name.startswith("PandaUI::bindingsProbeRead(")]
    expect(len(with_type) == 1 and excluded[with_type[0]] == reason,
           "the function written with a type that is left out is not left out with it: %s" % sorted(excluded)[:5])
    yield "left out with a reason, each is listed in the description; so is the function written with the type: " + with_type[0]


def check_screen(trees):
    if not SWIFT:
        yield "SKIPPED: no swiftc on this machine"
        return
    program = os.path.join(trees.tree("swift"), "examples", "hello-swift", "PandaUIHelloSwift")
    pictures = trees.path("screen")
    shutil.rmtree(pictures, ignore_errors=True)
    lines = [line.strip() for line in run([program, "--check", pictures]).splitlines() if line.strip()]
    expected = [
        'check: before: "Привет из Swift"',
        "check: the root as a reference: StackView, the same object",
        'check: pressed: "Поворот 1…"',
        "check: midway",
        "HelloScreen: turn 1 finished",
        'check: after: "Поворотов: 1"',
        'check: second window pressed: "Поворот 1…"',
        "check: second window closing",
        "HelloScreen: handlers released",
        "check: second window closed",
        "check: done",
        "HelloScreen: handlers released",
    ]
    expect(lines == expected, "the screen said:\n  %s\ninstead of:\n  %s" % ("\n  ".join(lines), "\n  ".join(expected)))
    for name in ("1-before.ppm", "2-midway.ppm", "3-after.ppm"):
        expect(os.path.getsize(os.path.join(pictures, name)) > 100000, "no picture %s" % name)
    before, midway, after = (read(os.path.join(pictures, name)) for name in ("1-before.ppm", "2-midway.ppm", "3-after.ppm"))
    expect(before != midway and midway != after and before != after, "the three pictures are not three different pictures")
    yield "the host takes the root from Swift and hands a view back as a reference: the same object, its owners kept"
    yield "the press changes the text, the turn is half way in the middle picture, the completion is called once"
    yield "a window closed in the middle of a turn: its handlers are released, the completion is not called (pictures: %s)" % pictures


def main():
    parser = argparse.ArgumentParser(description="Checks the bindings of PandaUI.", usage=__doc__)
    parser.add_argument("--work", help="the folder the checks build in (a temporary one, removed at the end, unless given)")
    parser.add_argument("--only", nargs="+", choices=CHECKS, help="the checks to run (all unless given)")
    parser.add_argument("--cmake-argument", action="append", default=[], help="one more argument of every configure")
    parser.add_argument("--jobs", type=int, default=os.cpu_count() or 4)
    arguments = parser.parse_args()

    work = os.path.abspath(arguments.work) if arguments.work else tempfile.mkdtemp(prefix="pandaui-bindings-")
    os.makedirs(work, exist_ok=True)
    trees = Trees(work, arguments.cmake_argument, arguments.jobs)
    checks = {
        "modes": check_modes,
        "header": check_header,
        "client": check_client,
        "generator": check_generator,
        "rust": check_rust,
        "property": check_property,
        "diagnostic": check_diagnostic,
        "screen": check_screen,
    }
    failed = []
    for name in arguments.only or CHECKS:
        started = time.time()
        try:
            for line in checks[name](trees):
                print("%-10s %s" % (name, line), flush=True)
            print("%-10s ok (%.0f s)" % (name, time.time() - started), flush=True)
        except Failed as failure:
            failed.append(name)
            print("%-10s FAILED: %s" % (name, failure), flush=True)
    if not arguments.work and not failed:
        shutil.rmtree(work, ignore_errors=True)
    elif failed:
        print("the build trees are left in " + work)
    print("bindings: %s" % ("FAILED: " + ", ".join(failed) if failed else "all checks passed"))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
