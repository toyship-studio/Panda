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
                do is an error of the call
    generator   the generator of Swift alone, on the description the build of the C ABI saved
    property    two methods of a new float property added to a header reach Swift by a rebuild
    diagnostic  a signature without a rule stops the build with the name of the method and the
                reason; left out in the rules with a reason, it is listed in the description
    screen      the screen of examples/hello-swift in a window: the press, the middle of the
                turn, its completion, and a window closed in the middle of a turn

What compiles Swift (property, screen) runs where the Swift module is built — on a Mac with
swiftc — and is reported as skipped elsewhere; the build with Swift of `modes` is there the build
of the Swift sources alone (PANDAUI_SWIFT_MODULE=OFF). Inside the engine repository GLM, Yoga and
GLFW are taken from its Vendor folder; elsewhere they are fetched by the build, or named with
--cmake-argument. Needs CMake, a C and C++ compiler, Clang and — for the Swift module — swiftc.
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
SWIFT = platform.system() == "Darwin" and shutil.which("swiftc") is not None
CHECKS = ["modes", "header", "client", "generator", "property", "diagnostic", "screen"]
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
    for described in description["classes"]:
        names += list(described.get("lifetime", {}).values())  # of the root of a hierarchy: one reference for its classes
        names += [constant["cName"] for constant in described["constants"]]
        names += [operation["cName"] for operation in described["constructors"] + described["methods"]]
        for described_property in described["properties"]:
            names.append(described_property["getter"]["cName"])
            if described_property["setter"]:
                names.append(described_property["setter"]["cName"])
    names += [function["cName"] for function in description["functions"]]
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
    for word in ("Python", "PANDAUI_BINDINGS_CLANG", "PANDAUI_SWIFTC", "PANDAUI_API_DESCRIPTION"):
        expect(word not in cache, "the default build knows of %s (CMakeCache.txt)" % word)
    for word in ("Python", "swift", "Swift", "clang++"):
        expect(word not in trees.configured["cpp"], "the default build said something of %s:\n%s" % (word, trees.configured["cpp"]))
    expect(not os.path.exists(os.path.join(cpp, "bindings")), "the default build made a folder of the bindings")
    yield "the default build: no Python, no Clang of the bindings, no Swift, nothing of bindings/ built"

    c = trees.tree("c")
    cache = read(os.path.join(c, "CMakeCache.txt")).decode("utf-8", errors="replace")
    expect("PANDAUI_SWIFTC" not in cache and not os.path.exists(os.path.join(c, "bindings", "swift")),
           "the build of the C ABI alone looked for Swift")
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
    library.pandaui_view_add_subview(label, other)
    unavailable = error()
    library.pandaui_label_set_text(None, data, len(data))
    null = error()
    library.pandaui_label_set_text_alignment(label, 77)
    invalid = error()
    library.pandaui_label_set_text(button, data, len(data))
    wrong = error()
    expect(unavailable[0] == codes["Unavailable"], "a subview added to a label: %r" % (unavailable,))
    expect(null[0] == codes["NullArgument"], "a null reference: %r" % (null,))
    expect(invalid[0] == codes["InvalidArgument"], "a number that is no case of the enum: %r" % (invalid,))
    expect(wrong[0] == codes["InvalidArgument"], "a button passed as a label: %r" % (wrong,))
    expect(error() == (0, None), "an error is left after it was taken")
    for view in (button, other, label):
        library.pandaui_view_release(view)
    yield "ctypes: four misuses are errors with a message (%s), and the objects are released" % unavailable[1]


def check_generator(trees):
    saved = description_of(trees.tree("c"))
    output = os.path.join(trees.path("generator"), "PandaUI.swift")
    os.makedirs(os.path.dirname(output), exist_ok=True)
    run([sys.executable, os.path.join(BINDINGS, "swift", "generate.py"), "--description", saved, "--output", output],
        env=dict(os.environ, PYTHONDONTWRITEBYTECODE="1"))
    text = read(output).decode("utf-8")
    classes = dict(re.findall(r"^public class (\w+)[^\n]*\n(.*?)^}\n", text, re.MULTILINE | re.DOTALL))
    expect("View" in classes and "Label" in classes, "the generated source has no View or no Label")
    expect(re.search(r"public var rotation: Float \{\s+get \{.*?pandaui_view_get_rotation.*?set \{.*?pandaui_view_set_rotation",
                     classes["View"], re.DOTALL), "View.rotation is not a property that is read and written")
    expect(re.search(r"public var letterSpacing: Float \{\s+get \{.*?pandaui_label_get_letter_spacing.*?set \{.*?pandaui_label_set_letter_spacing",
                     classes["Label"], re.DOTALL), "Label.letterSpacing is not a property that is read and written")
    expect(read(swift_source_of(trees.tree("swift"))) == read(output), "the generator alone wrote another source than the build with Swift")
    yield "the generator of Swift alone on the saved description: View.rotation and Label.letterSpacing are properties"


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

LABEL_ANCHOR = "    void addSubview(std::shared_ptr<View>) = delete;\n"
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
PROBE_UNSUPPORTED = "    void setBindingsProbeList(std::vector<std::pair<int, float>> list) {}\n"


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
        yield "SKIPPED: the Swift module is built on a Mac with swiftc"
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


def check_diagnostic(trees):
    copy = copy_of_the_library(trees, "diagnostic-sources")
    shutil.rmtree(trees.path("diagnostic"), ignore_errors=True)
    tree = trees.configure("diagnostic", ["-DPANDAUI_BUILD_BACKENDS=OFF", "-DPANDAUI_BINDINGS=c"], source=copy)
    trees.build(tree)
    header = os.path.join(copy, "include", "PandaUI", "Elements", "Label.hpp")
    edit(header, lambda text: text.replace(LABEL_ANCHOR, LABEL_ANCHOR + PROBE_UNSUPPORTED, 1))
    output, code = trees.build(tree, check=False)
    expect(code != 0, "a signature without a rule did not stop the build")
    lines = [line for line in output.splitlines() if "setBindingsProbeList" in line]
    expect(lines and "Label.hpp" in lines[0] and "PandaUI::Label::setBindingsProbeList" in lines[0] and "std::vector" in lines[0]
           and "no rule" in lines[0], "the build stopped without the name of the method and the reason:\n" + output[-3000:])
    yield "a signature without a rule stops the build: " + lines[0].strip()

    # Left out in the rules, with the reason: the build goes on and the description says so.
    reason = "A probe of the check of the bindings."

    def exclude(text):
        rules = json.loads(text)
        rules["exclude"].append({"member": "Label::setBindingsProbeList", "reason": reason})
        return json.dumps(rules, ensure_ascii=False, indent=4) + "\n"

    edit(os.path.join(copy, "bindings", "api", "rules.json"), exclude)
    trees.build(tree)
    excluded = [entry for entry in json.loads(read(description_of(tree)))["excluded"] if "setBindingsProbeList" in entry["member"]]
    expect(len(excluded) == 1 and excluded[0]["reason"] == reason, "the member left out is not listed in the description with its reason")
    yield "left out in the rules with a reason, it is listed in the description: " + excluded[0]["member"]

    # An exclusion that names nothing is a mistake of the rules, not a line that stays for ever.
    edit(header, lambda text: text.replace(PROBE_UNSUPPORTED, "", 1))
    output, code = trees.build(tree, check=False)
    expect(code != 0 and "setBindingsProbeList" in output, "an exclusion of a member that is not there went unnoticed:\n" + output[-2000:])
    yield "an exclusion that names no member stops the build too"


def check_screen(trees):
    if not SWIFT:
        yield "SKIPPED: the Swift module is built on a Mac with swiftc"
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
