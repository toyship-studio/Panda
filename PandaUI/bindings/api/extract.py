#!/usr/bin/env python3
"""Reads the public headers of a library through Clang and writes the description of its API.

    extract.py --rules rules.json [--rules more.json]... --output PandaUI.api.json
               --library-directory <include dir of the library>... [-I <include dir>]... [--clang clang++]

The description is what every generator of bindings reads instead of the headers: the adapter to
C (bindings/c/generate.py) and one generator per language (bindings/swift/generate.py). It names
the types, the properties and the calls of the library, the symbol and the signature each of them
has in C, who owns what crosses the border and how long a callback lives. It is the same text for
the same headers and rules: no paths of the machine, no dates, the order of the headers.

The rules (rules.json) say which classes, namespaces and functions are exported and which members
are left out, each with its reason. Everything public of an exported class, and every function of
an exported namespace, is either carried by a rule for its types, left out by a general rule
(README, "What is exported") or named in the rules; a member that is none of these stops the
extraction with its name and the reason. A part of a library that lives apart from it — a module
of an engine — adds its own rules as one more file: the lists of the files are joined. Only the
Python standard library and a Clang that prints its AST as JSON are needed.
"""

import argparse
import hashlib
import json
import os
import re
import subprocess
import sys
import textwrap

FORMAT_VERSION = 5

# The C++ spellings of the numbers that cross the border, and their kind in the description.
SCALARS = {
    "bool": "bool",
    "int": "int32",
    "int32_t": "int32",
    "unsigned int": "uint32",
    "unsigned": "uint32",
    "uint32_t": "uint32",
    "int64_t": "int64",
    "uint64_t": "uint64",
    "size_t": "usize",
    "std::size_t": "usize",
    "unsigned char": "uint8",
    "int8_t": "int8",
    "uint8_t": "uint8",
    "int16_t": "int16",
    "uint16_t": "uint16",
    "std::int8_t": "int8",
    "std::uint8_t": "uint8",
    "std::int16_t": "int16",
    "std::uint16_t": "uint16",
    "std::int32_t": "int32",
    "std::uint32_t": "uint32",
    "std::int64_t": "int64",
    "std::uint64_t": "uint64",
    "float": "float32",
    "double": "float64",
}

# The type each kind of number has in C.
C_SCALARS = {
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

STRINGS = {"std::string", "std::string_view"}

# What a list is named after when its items are numbers (PUFloat32List), texts or tokens; a list
# of anything else has the name of its items.
LIST_WORDS = {
    "string": "String",
    "token": "Token",
    "bool": "Bool",
    "int8": "Int8",
    "uint8": "UInt8",
    "int16": "Int16",
    "uint16": "UInt16",
    "int32": "Int32",
    "uint32": "UInt32",
    "int64": "Int64",
    "uint64": "UInt64",
    "usize": "USize",
    "float32": "Float32",
    "float64": "Float64",
}

# The lists of the rules a file of a part adds to (the first file names the library).
JOINED_RULES = ("headers", "objects", "values", "handles", "parts", "borrowed", "openEnums", "nullable", "worker",
                "anyThread", "protocols", "foreign", "adopt", "exclude")

# What crosses the border as it is, by value: a number, an enum, a handle, a plain structure, and
# a token — an address the library keeps for its caller and never looks behind.
PLAIN_KINDS = set(C_SCALARS) | {"enum", "handle", "struct", "token"}

# Where a type stands, in the words of a message, and what it takes there besides the plain kinds.
PLACES = {
    "parameter": "a parameter",
    "return": "a result",
    "field": "a field of a plain structure",
    "member": "a field of a value",
    "inout": "what a parameter hands back by reference",
    "item": "an item of a list",
    "callback": "a parameter of a callback",
    "result": "what a callback returns",
}
TAKES = {
    "parameter": {"string", "list", "object", "value", "callback", "borrowed", "part"},
    "return": {"void", "string", "list", "object", "value", "borrowed", "part"},
    "field": {"array"},
    "member": {"string", "list", "object", "value", "callback"},
    "inout": {"value"},
    "item": {"string", "object", "value"},
    "callback": {"string", "list", "object", "value", "borrowed"},
    "result": {"void", "string", "object"},
}
KIND_WORDS = {
    "void": "nothing ('void')",
    "string": "a text",
    "list": "a list",
    "array": "an array",
    "object": "an object",
    "value": "a value of a class",
    "callback": "a function",
    "borrowed": "an object of the library",
    "part": "a part of an object",
}

# Why a call of the C ABI did not do its work: the codes of the conventions, in their order.
ERRORS = [
    ("None", "No call of the thread has failed since its error was taken."),
    ("NullArgument", "A reference or a string that has to be there is null."),
    ("InvalidArgument", "A value is none of its type: a number that is no case of its enum, a reference to an object of another class."),
    ("Failed", "The library did not do it: it threw, or gave no object where it promises one. The message says which."),
]

ADVICE = "Give its type a rule (bindings/api/extract.py) or leave the member out in the rules, with the reason."

# What the comment of an operation says when the class keeps it for the classes derived from it.
KEPT = "Kept by %s for the classes derived from it: what the methods of a %s of one's own call."
# What `base` is for an object that is not of one's own: there is no method of a table to step
# over, so the method of the object is the whole of it.
BASE_OF = "`%s` as the class of the library has it. For a %s of one's own — made from its methods, or the %s of an " \
          "object of the caller — the method the table stands over: what a method of the table calls for the rest " \
          "of its work. For any other %s its method, as the library made it."


class Unsupported(Exception):
    """A type no rule carries: the reason, in words a person reads."""


class LeftOut(Unsupported):
    """A type the rules leave out: what is written with it is left out with it, for its reason."""

    def __init__(self, written, entry):
        Unsupported.__init__(self, "'%s' is left out by the rules" % written)
        self.entry = entry


def snake(name):
    """setAccessibilityIdentifier -> set_accessibility_identifier, ResizeEW -> resize_ew, IBeam -> i_beam,
    Physics3DAPI -> physics3d_api, readPixelsRGBA8 -> read_pixels_rgba8."""
    out = []
    for index, char in enumerate(name):
        if char.isupper():
            before = name[index - 1] if index else ""
            after = name[index + 1] if index + 1 < len(name) else ""
            # `3D` is the end of a word: the capital after it begins the next one.
            dimension = index > 1 and before.isupper() and name[index - 2].isdigit()
            # A capital after a digit goes on with the word (`3D`, `RGBA8`) unless a word begins
            # with it (`Vec2Like`).
            digit = before.isdigit() and after.islower()
            if index and (before.islower() or digit or dimension or (before.isupper() and after.islower())):
                out.append("_")
            out.append(char.lower())
        else:
            out.append(char)
    return "".join(out)


def lower_first(name):
    return name[:1].lower() + name[1:]


def upper_first(name):
    return name[:1].upper() + name[1:]


def split_arguments(text):
    """The arguments of a template or of a function type, split at the commas of the top level."""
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


def split_type(written):
    """A type as Clang prints it -> (the type without them, const, reference, pointer)."""
    text = " ".join(written.split())
    reference = None
    if text.endswith("&&"):
        reference, text = "rvalue", text[:-2].rstrip()
    elif text.endswith("&"):
        reference, text = "lvalue", text[:-1].rstrip()
    pointer = False
    if text.endswith("*") and not text.endswith("::*"):
        pointer, text = True, text[:-1].rstrip()
    const = False
    if text.startswith("const "):
        const, text = True, text[6:].lstrip()
    if text.endswith(" const"):
        const, text = True, text[:-6].rstrip()
    return text, const, reference, pointer


# A line that only names a section of a class (`/* ----- Layout ----- */`): Clang hands it over
# with the comment of the member the section begins with, and it says nothing of that member.
BANNER = re.compile(r"^\s*-{4,}.*-{4,}\s*$")


def comment_text(node):
    """The comment Clang attached to a declaration, as plain lines."""
    for child in node.get("inner", []):
        if child.get("kind") != "FullComment":
            continue
        lines = []

        def collect(part):
            if part.get("kind") == "TextComment":
                lines.append(part.get("text", ""))
            for inner in part.get("inner", []):
                collect(inner)

        paragraphs = []
        for paragraph in child.get("inner", []):
            lines = []
            collect(paragraph)
            lines = [line for line in lines if not BANNER.match(line)]
            text = "\n".join(line[1:] if line.startswith(" ") else line for line in lines).strip()
            if text:
                paragraphs.append(text)
        return "\n\n".join(paragraphs)
    return ""


class Ast:
    """What Clang says of the headers: the declarations of one namespace, by qualified name."""

    def __init__(self, roots, namespace, include_directories, adopted=()):
        self.namespace = namespace
        self.include_directories = [os.path.realpath(directory) for directory in include_directories]
        self.records = {}  # qualified name -> the definition of a class or a struct
        self.enums = {}  # qualified name -> EnumDecl
        self.aliases = {}  # qualified name -> (the type as written, the scope it was written in)
        self.alias_nodes = {}  # qualified name -> the declaration of the alias
        self.usings = {}  # the qualified name of a namespace -> [(what a using-declaration names, its node)]
        self.functions = {}  # qualified name -> [FunctionDecl]
        self.variables = {}  # qualified name -> VarDecl: what a namespace declares besides functions
        self.templates = {}  # qualified name -> the templates declared by it (the overloads of a function), where a caller can reach them
        self.hidden = set()  # the types and the templates a class declares for itself: not public
        self.flag_enums = set()  # the enums with an operator| of their own
        self.namespaces = {}  # qualified name -> the first NamespaceDecl of it
        self._file = ""
        self._line = 0
        self._own = re.compile(r"(?<![A-Za-z0-9_:])%s::" % re.escape(namespace))
        for root in roots:
            self._spell(root)
            self._locate(root)
        # The namespace of the library, and those of the libraries whose types it takes for its
        # own (the rules, "adopt"): the same tables, each declaration by its own name.
        names = {namespace} | {name.split("::")[0] for name in adopted}
        own = [root for root in roots if root.get("kind") == "NamespaceDecl" and root.get("name") in names]
        for root in own:
            self._scan(root, [root["name"]])
        for root in own:
            self._shorten(root, [root["name"]])
        self.aliases = {name: (self._short(written, scope), scope) for name, (written, scope) in self.aliases.items()}

    # A type is read as Clang prints it, and one version of Clang prints in full what another
    # prints as it is written: `Color PandaUI::Theme::*` and `Color Theme::*`; the parameter
    # `const PandaUI::UIRenderer::RectData &` of a member of UIRenderer (Clang 15) and `const
    # RectData &`. The description is the same text whichever Clang read the headers: every type
    # is brought to one form before anything reads it. The namespace of the library is taken out
    # (_spell), then what the place of a type says without it (_shorten).
    def _spell(self, node):
        if isinstance(node, dict):
            for key, value in node.items():
                if key == "qualType" and isinstance(value, str):
                    node[key] = self._own.sub("", " ".join(value.split()))
                elif isinstance(value, (dict, list)):
                    self._spell(value)
        elif isinstance(node, list):
            for child in node:
                self._spell(child)

    def _shorten(self, node, scope):
        for child in node.get("inner", []):
            if child.get("kind") in ("NamespaceDecl", "CXXRecordDecl") and child.get("name"):
                for base in child.get("bases", []):
                    self._shorten_types(base, scope)
                self._shorten(child, scope + [child["name"]])
            else:
                self._shorten_types(child, scope)

    def _shorten_types(self, node, scope):
        for key, value in node.items():
            if key == "qualType" and isinstance(value, str):
                node[key] = self._short(value, scope)
            elif isinstance(value, dict):
                self._shorten_types(value, scope)
            elif isinstance(value, list):
                for child in value:
                    if isinstance(child, dict):
                        self._shorten_types(child, scope)

    PATH = re.compile(r"(?<![A-Za-z0-9_:])(?:[A-Za-z_]\w*::)+[A-Za-z_]\w*")

    def _short(self, written, scope):
        """A type with every name of it as short as it may be written in `scope`."""
        def nearest(match):
            found = self.find(match.group(), scope) or self.named(match.group())
            names = match.group().split("::")
            for first in range(len(names) - 1, 0, -1) if found else ():
                if self.find("::".join(names[first:]), scope) == found:
                    return "::".join(names[first:])
            return match.group()
        return self.PATH.sub(nearest, written) if "::" in written else written

    # Clang prints the file and the line of a location only where they differ from those of the
    # location printed before it, so the whole dump is walked in its order once.
    def _read_location(self, location):
        if not isinstance(location, dict):
            return
        if "spellingLoc" in location or "expansionLoc" in location:
            self._read_location(location.get("spellingLoc"))
            self._read_location(location.get("expansionLoc"))
            return
        if "file" in location:
            self._file = location["file"]
        if "line" in location:
            self._line = location["line"]

    def _locate(self, node):
        for key, value in list(node.items()):
            if key == "loc":
                self._read_location(value)
                node["_file"], node["_line"] = self._file, self._line
            elif key == "range":
                self._read_location(value.get("begin"))
                self._read_location(value.get("end"))
            elif key == "inner":
                for child in value:
                    if isinstance(child, dict):
                        self._locate(child)

    def _scan(self, node, scope, public=True):
        record = node.get("kind") == "CXXRecordDecl"
        access = "public" if node.get("tagUsed") in ("struct", "union") else "private"
        for child in node.get("inner", []):
            kind, name = child.get("kind"), child.get("name")
            if kind == "AccessSpecDecl":
                access = child.get("access", access)
                continue
            qualified = "::".join(scope + [name]) if name else None
            reachable = public and (not record or access == "public")
            if kind == "NamespaceDecl" and name:
                self.namespaces.setdefault(qualified, child)
                self._scan(child, scope + [name])
            elif kind == "CXXRecordDecl" and name and not child.get("isImplicit"):
                if child.get("completeDefinition"):
                    self.records[qualified] = child
                    if not reachable:
                        self.hidden.add(qualified)
                    self._scan(child, scope + [name], reachable)
            elif kind == "EnumDecl" and name:
                self.enums[qualified] = child
                if not reachable:
                    self.hidden.add(qualified)
            elif kind in ("TypeAliasDecl", "TypedefDecl") and name:
                self.aliases[qualified] = (child.get("type", {}).get("qualType", ""), list(scope))
                if reachable:
                    self.alias_nodes.setdefault(qualified, child)
            elif kind == "UsingDecl" and name and not record:
                self.usings.setdefault("::".join(scope), []).append((name, child))
            elif kind in ("ClassTemplateDecl", "FunctionTemplateDecl", "TypeAliasTemplateDecl", "VarTemplateDecl") and name:
                if reachable and not name.startswith("operator"):
                    self.templates.setdefault(qualified, []).append(child)
            elif kind == "VarDecl" and name and not record:
                self.variables.setdefault(qualified, child)
            elif kind == "FunctionDecl" and name and not record:
                self.functions.setdefault(qualified, []).append(child)
                if name == "operator|":
                    parameters = [p for p in child.get("inner", []) if p.get("kind") == "ParmVarDecl"]
                    if len(parameters) == 2:
                        found = self.find(split_type(parameters[0].get("type", {}).get("qualType", ""))[0], scope)
                        if found and found[0] == "enum":
                            self.flag_enums.add(found[1])

    def find(self, name, scope):
        """A name as it is written in `scope` -> ("record" | "enum" | "alias", its qualified name)."""
        scopes = [list(scope[:depth]) for depth in range(len(scope), 0, -1)]
        # What a class inherits is in its scope too: a type or an alias of a base class.
        if len(scope) > 1:
            for base in self.bases_of("::".join(scope)):
                scopes.insert(1, base.split("::"))
        for candidate_scope in scopes:
            found = self.named("::".join(candidate_scope + [name]))
            if found:
                return found
        return None

    def named(self, qualified):
        """The same for a name written from the top."""
        for kind, table in (("alias", self.aliases), ("enum", self.enums), ("record", self.records)):
            if qualified in table:
                return kind, qualified
        return None

    def bases_of(self, qualified):
        """The classes of the namespace a class derives from, nearest first, with theirs."""
        record = self.records.get(qualified)
        result = []
        if not record:
            return result
        for base in record.get("bases", []):
            written = split_type(base.get("type", {}).get("qualType", ""))[0]
            found = self.find_record(written, qualified.split("::")[:-1])
            if found:
                result.append(found)
                result.extend(self.bases_of(found))
        return result

    def find_record(self, name, scope):
        for depth in range(len(scope), 0, -1):
            qualified = "::".join(list(scope[:depth]) + [name])
            if qualified in self.records:
                return qualified
        return None

    def functions_in(self, qualified):
        """The functions declared in a namespace itself, in the order of their declarations."""
        depth = qualified.count("::") + 1
        result = []
        for name, nodes in self.functions.items():
            if name.startswith(qualified + "::") and name.count("::") == depth:
                result.extend(nodes)
        return result

    def variables_in(self, qualified):
        """The variables declared in a namespace itself, in the order of their declarations."""
        depth = qualified.count("::") + 1
        return [node for name, node in self.variables.items()
                if name.startswith(qualified + "::") and name.count("::") == depth]

    def where(self, node):
        """`PandaUI/Elements/Label.hpp:98` — the place of a declaration, from an include directory."""
        return "%s:%d" % (self.header(node), node.get("_line", 0))

    def header(self, node):
        path = node.get("_file", "")
        if not path:
            return ""
        real = os.path.realpath(path)
        for directory in self.include_directories:
            if real.startswith(directory + os.sep):
                return real[len(directory) + 1 :].replace(os.sep, "/")
        return os.path.basename(real)


def members_of(record):
    """The declarations of a class with the access each has."""
    access = "public" if record.get("tagUsed") == "struct" else "private"
    for member in record.get("inner", []):
        if member.get("kind") == "AccessSpecDecl":
            access = member.get("access", access)
            continue
        yield access, member


def parameters_of(function):
    return [child for child in function.get("inner", []) if child.get("kind") == "ParmVarDecl"]


def written_signature(function):
    return "(%s)" % ", ".join(" ".join(p.get("type", {}).get("qualType", "").split()) for p in parameters_of(function))


def written_member(function):
    """`(Rect) const`: the parameters of a member and its const, as its declaration has them."""
    return written_signature(function) + (" const" if function.get("kind") == "CXXMethodDecl" and is_const(function) else "")


def is_const(function):
    written = function.get("type", {}).get("qualType", "")
    return written.rstrip().endswith(" const") or " const " in written[written.rfind(")") :] + " "


def return_type_of(function):
    written = function.get("type", {}).get("qualType", "")
    depth = 0
    # `const std::function<void (Button &)> &(int) const`: the parameters open at the last
    # parenthesis of the top level.
    opening = -1
    for index, char in enumerate(written):
        if char in "<":
            depth += 1
        elif char in ">":
            depth -= 1
        elif char == "(" and depth == 0:
            opening = index
            break
    return written[:opening].strip() if opening >= 0 else written


def says_nothing(node):
    """Whether an initializer says nothing itself — `{}`, `T()` — so that the value is the one
    the declarations of the type give: every member takes its own default."""
    kind = node.get("kind")
    if kind in ("CXXDefaultInitExpr", "ImplicitValueInitExpr"):
        return True
    if kind == "InitListExpr":
        return all(says_nothing(child) for child in node.get("inner", []))
    if kind in ("CXXConstructExpr", "CXXTemporaryObjectExpr"):
        return not [child for child in node.get("inner", []) if child.get("kind") != "CXXDefaultArgExpr"]
    return False


def default_of(parameter):
    """The default value of a parameter, where it is a literal the description can carry."""
    if "init" not in parameter:
        return None
    expressions = [child for child in parameter.get("inner", []) if child.get("kind") != "FullComment"]
    if not expressions:
        return None
    node = expressions[0]
    wrappers = ("ExprWithCleanups", "CXXBindTemporaryExpr", "ImplicitCastExpr", "MaterializeTemporaryExpr",
                "CXXFunctionalCastExpr", "ConstantExpr")
    while node.get("kind") in wrappers and node.get("inner"):
        node = node["inner"][0]
    kind = node.get("kind")
    negative = False
    if kind == "UnaryOperator" and node.get("opcode") == "-" and node.get("inner"):
        negative, node = True, node["inner"][0]
        kind = node.get("kind")
    if kind == "CXXBoolLiteralExpr":
        return {"kind": "bool", "value": bool(node.get("value"))}
    if kind in ("IntegerLiteral", "FloatingLiteral"):
        value = float(node.get("value", "0"))
        if negative:
            value = -value
        if kind == "IntegerLiteral":
            return {"kind": "number", "value": int(value)}
        return {"kind": "number", "value": value}
    if kind == "DeclRefExpr" and node.get("referencedDecl", {}).get("kind") == "EnumConstantDecl":
        return {"kind": "case", "name": node["referencedDecl"].get("name", "")}
    if kind == "CXXNullPtrLiteralExpr" or says_nothing(node):
        return {"kind": "empty"}
    if kind in ("CXXConstructExpr", "CXXTemporaryObjectExpr"):
        # `nullptr` for what is made of one — a function nobody wrote — is the empty value too.
        given = [child for child in node.get("inner", []) if child.get("kind") != "CXXDefaultArgExpr"]
        while len(given) == 1 and given[0].get("kind") in wrappers and given[0].get("inner"):
            given = [given[0]["inner"][0]]
        if len(given) == 1 and given[0].get("kind") == "CXXNullPtrLiteralExpr":
            return {"kind": "empty"}
    # Any other expression is not carried: the parameter is required in the other languages.
    return {"kind": "expression"}


class Extractor:
    def __init__(self, ast, rules, imports=None):
        self.ast = ast
        self.rules = rules
        self.namespace = rules["namespace"]
        self.prefix = rules["abi"]["prefix"]
        self.type_prefix = rules["abi"]["typePrefix"]
        # The namespaces of other libraries whose types are types of this one: the longest first.
        self.adopt = sorted(rules.get("adopt", []), key=lambda entry: -len(entry["namespace"]))
        self.adopted_roots = {entry["namespace"].split("::")[0] for entry in self.adopt}
        # The libraries whose types are named as they are: their descriptions, by namespace.
        self.imports = imports or {}
        self.imported = {}  # the library -> {"enums": {name: entry}, "structs": {name: entry}}, as they are used
        self.claimed = {}  # the name of a type in the description -> the declaration that has it
        self.objects = [self.qualify(name) for name in rules.get("objects", [])]
        # The classes of objects the code of a user derives from (the rules, "protocols", of a
        # class "objects" names too): an object of one is made from a table of its methods, and so
        # is one of every exported class derived from it.
        self.derived_from = {self.qualify(name) for name in rules.get("protocols", [])} & set(self.objects)
        self.derived_from |= {name for name in self.objects if self.derived_from.intersection(ast.bases_of(name))}
        self.values = [self.qualify(name) for name in rules.get("values", [])]
        self.parts = [self.qualify(name) for name in rules.get("parts", [])]
        # An object the library owns and lends: the class, and the function of the library that
        # says whether the object at an address is still there.
        self.borrowed = {self.qualify(entry["class"]): entry for entry in rules.get("borrowed", [])}
        self.open_enums = {self.qualify(name) for name in rules.get("openEnums", [])}
        self.headers = set(rules["headers"])
        # What is left out, each with its reason: a header (or a folder of them, "…/") with all
        # it declares, a type with what is written with it, a member — a method, a function, a
        # constant, a template — by its name.
        self.exclusions = [dict(entry, used=False) for entry in rules.get("exclude", [])]
        self.problems = []
        for entry in self.exclusions:
            if len([key for key in ("header", "namespace", "type", "member") if key in entry]) != 1 or not entry.get("reason"):
                self.problems.append("rules: an exclusion names a \"header\", a \"namespace\", a \"type\" or a \"member\", "
                                     "and gives its \"reason\": %s" % json.dumps({k: v for k, v in entry.items() if k != "used"}))
        self.left_out_scopes = {}
        for entry in self.exclusions:
            if "type" in entry or "namespace" in entry:
                name = entry.get("type") or entry["namespace"]
                self.left_out_scopes[name if name.startswith(self.namespace + "::") else self.namespace + "::" + name] = entry
        self.left_out_headers = [entry for entry in self.exclusions if "header" in entry]
        self.nullable = [dict(entry, used=False) for entry in rules.get("nullable", [])]
        # The callbacks the library calls on a thread of its own (the work of a job), by the
        # function and the parameter that takes each: nothing of a signature says it.
        self.worker = [dict(entry, used=False) for entry in rules.get("worker", [])]
        for entry in self.worker:
            if not entry.get("member") or not entry.get("parameter") or not entry.get("reason"):
                self.problems.append("rules: a callback of a worker thread is named by its \"member\" and \"parameter\", "
                                     "with the \"reason\": %s" % json.dumps({k: v for k, v in entry.items() if k != "used"}))
        # The functions that may be called on any thread — arithmetic, a line of the log: the rest
        # of an API belongs to the main thread, and a language that guards it lets these be.
        self.any_thread = [dict(entry, used=False) for entry in rules.get("anyThread", [])]
        for entry in self.any_thread:
            if ("member" in entry) == ("namespace" in entry) or not entry.get("reason"):
                self.problems.append("rules: what may be called on any thread is a \"member\" (a function) or a \"namespace\" "
                                     "of functions, with the \"reason\": %s" % json.dumps({k: v for k, v in entry.items() if k != "used"}))
        self.foreign = list(rules.get("foreign", []))
        self.enums = {}  # qualified -> description, in the order they were first met
        self.structs = {}
        self.callbacks = {}
        self.lists = {}
        self.plain_cache = {}
        self.record_cache = {}
        self.records = []  # the values found by their use, in the order they were first met
        self.part_owners = {}  # the name of a part -> (the class it is a part of, how it is reached)
        self.excluded = []
        self.handles = {}  # qualified -> description, in the order of the rules
        for name in rules.get("handles", []):
            described = self.describe_handle(self.qualify(name))
            if described:
                self.handles[self.qualify(name)] = described

    def qualify(self, name):
        """A name of the rules -> the declaration it names: `Net::Response` is an alias of the
        library for a class of a namespace it adopts."""
        qualified, seen = name if name.startswith(self.namespace + "::") else self.namespace + "::" + name, set()
        while qualified in self.ast.aliases and qualified not in seen:
            seen.add(qualified)
            underlying, scope = self.ast.aliases[qualified]
            base = split_type(underlying)[0]
            found = None if "<" in base else self.ast.find(base, scope) if "::" not in base else self.find_qualified(base, scope)
            if not found:
                break
            qualified = found[1]
        return qualified

    def library_name(self, qualified):
        """The name a declaration has in the library: its own — or, for one of a namespace the
        rules adopt, the name it has in the namespace of the library that takes it."""
        for entry in self.adopt:
            if qualified == entry["namespace"] or qualified.startswith(entry["namespace"] + "::"):
                inside = [entry["as"]] if entry.get("as") else []
                return "::".join([self.namespace] + inside) + qualified[len(entry["namespace"]):]
        return qualified

    def short(self, qualified):
        """PandaUI::Length::Unit -> LengthUnit: the name of a type in the description."""
        return "".join(self.library_name(qualified).split("::")[1:])

    def claim(self, qualified, node):
        """One name of the description is one declaration."""
        name = self.short(qualified)
        other = self.claimed.setdefault(name, qualified)
        if other != qualified:
            self.problem(node, qualified, "the type has the name '%s' in the description, and so has %s" % (name, other))

    def c_type_name(self, qualified):
        return self.type_prefix + self.short(qualified)

    def scope_of(self, qualified):
        """`Bamboo::Physics3DAPI::RaycastHit` -> ("Physics3DAPI", "RaycastHit"): the exported type a
        type is declared in — the name it has in the description — and its own name there. A
        language that nests types writes it so."""
        parts = self.library_name(qualified).split("::")
        return ("".join(parts[1:-1]) or None), parts[-1]

    def problem(self, node, what, reason):
        self.problems.append("%s: %s: %s" % (self.ast.where(node), what, reason))

    def left_out_header(self, header):
        """The rule that leaves a header out: by its name, or by a folder it is in ("…/")."""
        for entry in self.left_out_headers:
            if header == entry["header"] or (entry["header"].endswith("/") and header.startswith(entry["header"])):
                entry["used"] = True
                return entry
        return None

    def left_out(self, qualified):
        """The rule that leaves a type or a namespace out: by its name, by the name of a type or
        of a namespace it is declared in, or by the header that declares it."""
        for name in dict.fromkeys((qualified, self.library_name(qualified))):
            scope = name.split("::")
            for depth in range(len(scope), 1, -1):
                entry = self.left_out_scopes.get("::".join(scope[:depth]))
                if entry:
                    entry["used"] = True
                    return entry
        if qualified.split("::")[0] != self.namespace:
            return None  # of a namespace the rules adopt: its headers are not those of the library
        node = self.ast.records.get(qualified) or self.ast.enums.get(qualified) or (self.ast.templates.get(qualified) or [None])[0]
        return self.left_out_header(self.ast.header(node)) if node else None

    # ---------------------------------------------------------------- types

    def resolve(self, written, scope, role):
        """A type as written in `scope` -> its description; `role` is where it stands:
        "parameter", "return", "field" (of a plain structure), "member" (a field of a value),
        "callback" (a parameter of one), "result" (what a callback returns), "inout" (what a
        parameter taken by a reference to non-const refers to) or "item" (of a list)."""
        described = self.shape(written, scope, role)
        kind = described["kind"]
        if kind not in PLAIN_KINDS and kind not in TAKES[role]:
            raise Unsupported("%s ('%s') cannot be %s" % (KIND_WORDS[kind], written, PLACES[role]))
        return described

    def shape(self, written, scope, role):
        base, const, reference, pointer = split_type(written)
        if base == "void":
            if not pointer and not reference:
                return {"kind": "void"}
            if pointer and not reference and not const:
                return {"kind": "token"}
            raise Unsupported("'%s' is an address of data: what is passed there has no form outside C++" % written)
        if base == "char" and pointer and const and not reference:
            # A text the caller keeps: it ends with a zero in C++ and is a string everywhere else.
            return {"kind": "string", "cpp": "pointer"}
        if base in SCALARS:
            if pointer or (reference and not const):
                raise Unsupported("'%s' hands a number out by address" % written)
            return {"kind": SCALARS[base]}
        if base in STRINGS:
            if pointer or (reference and not const):
                raise Unsupported("'%s' hands a string out by address: a result comes back as the return value" % written)
            return {"kind": "string"}
        if base == "std::filesystem::path":
            # The path of a file is its text in UTF-8, on every system.
            if pointer or (reference and not const) or role in ("callback", "result"):
                raise Unsupported("'%s': a path is passed and returned whole: by value or by a reference to const" % written)
            return {"kind": "string", "cpp": "path"}
        if "<" in base and base.endswith(">"):
            return self.resolve_template(base, const, reference, pointer, scope, role, written)
        if base.endswith("::*") or "::*" in base:
            raise Unsupported("'%s' is a pointer to a member: it has no form in C" % written)
        if base.split("::")[0] in self.imports:
            return self.import_type(base, const, reference, pointer, written)
        found = self.ast.find(base, scope) if "::" not in base else self.find_qualified(base, scope)
        if not found:
            raise Unsupported("the type '%s' is not a type of %s the rules know" % (written, self.namespace))
        kind, qualified = found
        if kind != "alias" and self.left_out(qualified):
            raise LeftOut(written, self.left_out(qualified))
        if kind == "alias":
            underlying, alias_scope = self.ast.aliases[qualified]
            if split_type(underlying)[3] and not pointer and (const or not reference):
                # The name of an address (`TreeItem`): const says nothing of what it names.
                return self.shape(underlying, alias_scope, role)
            composed = ("const " if const else "") + underlying + (" *" if pointer else "")
            composed += {"lvalue": " &", "rvalue": " &&", None: ""}[reference]
            return self.shape(composed, alias_scope, role)
        if kind == "enum":
            if pointer or (reference and not const):
                raise Unsupported("'%s' hands a value out by address" % written)
            return {"kind": "enum", "name": self.enum(qualified)["name"]}
        return self.resolve_record(qualified, const, reference, pointer, role, written)

    def import_type(self, base, const, reference, pointer, written):
        """A type of another library that has a description of its own (the rules, "imports"): it
        is the type of that library in every language, named with the library: `PandaUI.Font`."""
        description = self.imports[base.split("::")[0]]
        library = description["library"]
        for kind, key in (("enum", "enums"), ("struct", "structs")):
            for entry in description[key]:
                if entry["cpp"] == base:
                    if pointer or (reference and not const):
                        raise Unsupported("'%s' hands a value out by address" % written)
                    self.note_import(description, key, entry)
                    return {"kind": kind, "name": "%s.%s" % (library, entry["name"]), "library": library}
        raise Unsupported("'%s' is of %s: an enum or a plain structure of another library is taken as it is, and this "
                          "is neither in its description" % (written, library))

    def note_import(self, description, key, entry):
        """An imported type goes into the description with the types its fields are of."""
        used = self.imported.setdefault(description["library"], {"enums": {}, "structs": {}})
        if entry["name"] in used[key]:
            return
        used[key][entry["name"]] = entry
        for field in entry.get("fields", []):
            described = field["type"]
            for kind, other in (("enum", "enums"), ("struct", "structs")):
                if described["kind"] == kind:
                    self.note_import(description, other, next(e for e in description[other] if e["name"] == described["name"]))

    def find_qualified(self, base, scope):
        parts = base.split("::")
        if parts[0] == self.namespace:
            parts = parts[1:]
        elif parts[0] in self.adopted_roots:
            return self.ast.named(base)  # a type of a namespace the rules adopt
        first = self.ast.find(parts[0], scope)
        return self.ast.named("::".join([first[1]] + parts[1:])) if first else None

    def resolve_template(self, base, const, reference, pointer, scope, role, written):
        name, arguments = base[: base.index("<")], base[base.index("<") + 1 : -1]
        if name == "std::shared_ptr":
            if pointer or (reference and not const):
                raise Unsupported("'%s' hands an object out by address" % written)
            inner, _, _, _ = split_type(arguments)
            found = self.ast.find(inner, scope) if "::" not in inner else self.find_qualified(inner, scope)
            if found and found[0] == "record" and self.left_out(found[1]):
                raise LeftOut(written, self.left_out(found[1]))
            if not found or found[0] != "record" or found[1] not in self.objects:
                raise Unsupported("'%s' holds the class '%s', which is not exported: name it in \"objects\" of the rules" % (written, inner))
            if role == "callback":
                raise Unsupported("'%s': a callback is given its objects by reference" % written)
            # What a field holds, or a callback returns, may be no object at all.
            return {"kind": "object", "class": self.short(found[1]), "nullable": role in ("member", "result"), "cpp": "shared"}
        if name == "std::vector":
            if pointer or (reference and not const) or role == "item":
                raise Unsupported("'%s': a list is passed and returned whole: by value or by a reference to const" % written)
            item = self.resolve(arguments, scope, "item")
            if item["kind"] == "object":
                # A list holds objects: where the library has none to give, the list has no item.
                item = dict(item, nullable=False)
            described = {"kind": "list", "name": self.list_of(item), "of": item}
            if item["kind"] in C_SCALARS:
                # The numbers as the library writes them: two spellings of one kind (`long long`
                # and `int64_t`) may be two types of a vector. A name the library gives a number
                # (`LayoutID`) is written whole: the adapter is outside its namespace.
                number = split_type(arguments)[0]
                found = self.ast.find(number, scope) if "::" not in number else None
                described["cpp"] = found[1] if found and found[0] == "alias" else number
            return described
        if name == "std::span":
            # The items of the caller, read during the call and not kept: the numbers where they
            # are, with their count.
            item_written = split_arguments(arguments)[0]
            item_base, item_const, item_reference, item_pointer = split_type(item_written)
            if pointer or (reference and not const) or role != "parameter":
                raise Unsupported("'%s': a span is what a parameter reads: by value or by a reference to const" % written)
            if not item_const or item_reference or item_pointer or item_base not in SCALARS:
                raise Unsupported("'%s': a span lends numbers that are only read ('std::span<const float>')" % written)
            item = {"kind": SCALARS[item_base]}
            return {"kind": "list", "name": self.list_of(item), "of": item, "cpp": item_base, "span": True}
        if name == "std::array":
            parts = split_arguments(arguments)
            item_base = split_type(parts[0])[0] if parts else ""
            if role != "field" or pointer or reference:
                raise Unsupported("an array ('%s') is a field of a plain structure" % written)
            if len(parts) != 2 or not parts[1].isdigit() or item_base not in SCALARS or split_type(parts[0])[1:] != (False, None, False):
                raise Unsupported("'%s': an array of a plain structure is of numbers, in a number that is written" % written)
            return {"kind": "array", "of": {"kind": SCALARS[item_base]}, "count": int(parts[1]), "cpp": "std"}
        if name == "std::function":
            if pointer or reference == "rvalue" or (reference and not const):
                raise Unsupported("'%s': a callback is taken by value (kept) or by a reference to const (called at once)" % written)
            if role == "member" and reference:
                raise Unsupported("'%s': a function a value holds is kept" % written)
            lifetime = "scoped" if reference else "retained"
            return {"kind": "callback", "name": self.callback(arguments, lifetime, scope)}
        if name == "std::optional":
            if pointer or (reference and not const):
                raise Unsupported("'%s' hands a value out by address" % written)
            inner = self.shape(arguments, scope, role)
            if inner["kind"] == "value":
                return dict(inner, nullable=True)
            if inner["kind"] in PLAIN_KINDS and inner["kind"] != "token" and role in ("return", "member", "parameter"):
                # A number, an enum, a structure that may be absent: said next to the value.
                return dict(inner, optional=True)
            raise Unsupported("'%s': what may be absent is a value of a class or a plain value, as a parameter, a result "
                              "or a field of a value" % written)
        raise Unsupported("'%s' is a %s: there is no rule for it" % (written, name))

    def resolve_record(self, qualified, const, reference, pointer, role, written):
        if qualified in self.handles:
            if pointer or (reference and not const):
                raise Unsupported("'%s' hands a handle out by address" % written)
            return {"kind": "handle", "name": self.handles[qualified]["name"]}
        if qualified in self.objects:
            if pointer:
                if role == "callback":
                    raise Unsupported("'%s': a callback is given its objects by reference" % written)
                return {"kind": "object", "class": self.short(qualified), "nullable": True, "cpp": "pointer"}
            if reference == "lvalue":
                if role == "return":
                    raise Unsupported("'%s' hands out a part of the object by reference" % written)
                return {"kind": "object", "class": self.short(qualified), "nullable": False, "cpp": "reference"}
            raise Unsupported("'%s': an object is passed as std::shared_ptr, a reference or a pointer, never copied" % written)
        if qualified in self.borrowed:
            if pointer:
                return {"kind": "borrowed", "class": self.short(qualified), "nullable": True}
            if reference == "lvalue":
                return {"kind": "borrowed", "class": self.short(qualified), "nullable": False}
            raise Unsupported("'%s': an object of the library is passed by reference or by pointer, never copied" % written)
        if qualified in self.parts:
            if reference != "lvalue" or pointer:
                raise Unsupported("'%s': a part of an object is reached by reference, through its object" % written)
            return {"kind": "part", "class": self.short(qualified)}
        if qualified not in self.values:
            reason = self.plain(qualified)
            if not isinstance(reason, str):
                if pointer and const and not reference and role == "return":
                    return {"kind": "struct", "name": reason["name"], "optional": True}
                if pointer or (reference and not const):
                    raise Unsupported("'%s' hands a structure out by address: a result comes back as the return value" % written)
                return {"kind": "struct", "name": reason["name"]}
            record = self.record(qualified)
            if isinstance(record, str):
                raise Unsupported("'%s' is not exported, is no plain structure (%s) and no value (%s)" % (written, reason, record))
        if self.is_unique(qualified):
            # A value of one owner is lent for a call where it is; nothing hands a copy of it over.
            if role == "parameter" and const and reference == "lvalue" and not pointer:
                return {"kind": "value", "class": self.short(qualified)}
            raise Unsupported("'%s': the class forbids its copy, so a value of it has one owner — it is passed to a "
                              "function by a reference to const and to nothing else" % written)
        if pointer and const and not reference and role == "return":
            # What the library has or has not (`const Header *header(name)`): a copy, or nothing.
            return {"kind": "value", "class": self.short(qualified), "nullable": True, "cpp": "pointer"}
        if pointer or (reference and not const):
            raise Unsupported("'%s' hands a value out by address" % written)
        return {"kind": "value", "class": self.short(qualified)}

    def is_unique(self, qualified):
        """Whether a class forbids its copy (`Group(const Group &) = delete`): such a value has
        one owner — it is made, used where it is and let go, never copied."""
        record = self.ast.records.get(qualified)
        if not record:
            return False
        own = qualified.split("::")[-1]
        for _, member in members_of(record):
            if member.get("kind") != "CXXConstructorDecl" or not member.get("explicitlyDeleted"):
                continue
            parameters = parameters_of(member)
            if len(parameters) == 1:
                base, const, reference, _ = split_type(parameters[0].get("type", {}).get("qualType", ""))
                if const and reference == "lvalue" and base.split("::")[-1] == own:
                    return True
        return False

    def describe_handle(self, qualified):
        """A handle: a class of one number that names something the library holds. It crosses the
        border as the number, and 0 names nothing."""
        record = self.ast.records.get(qualified)
        if not record:
            self.problems.append("%s: the handle is named in the rules and is not declared in the headers" % qualified)
            return None
        numbers, read, readers, make, constants = [], None, [], None, []
        for access, member in members_of(record):
            kind, name = member.get("kind"), member.get("name", "")
            if kind == "FieldDecl":
                numbers.append(SCALARS.get(split_type(member.get("type", {}).get("qualType", ""))[0]))
                if access == "public":
                    read = "{value}.%s" % name
            elif access != "public" or member.get("isImplicit"):
                continue
            elif kind == "CXXMethodDecl" and not parameters_of(member) and is_const(member):
                readers.append((SCALARS.get(return_type_of(member)), "{value}.%s()" % name))
            elif kind == "CXXConstructorDecl" and len(parameters_of(member)) == 1:
                make = "%s({id})" % qualified
            elif kind == "VarDecl" and member.get("storageClass") == "static":
                # A text constant of the handle goes with it: the kind of the assets it names.
                node = member
                while node.get("kind") != "StringLiteral" and node.get("inner"):
                    node = [child for child in node["inner"] if child.get("kind") != "FullComment"][0]
                value = node.get("value", "") if node.get("kind") == "StringLiteral" else ""
                if len(value) >= 2 and value[0] == value[-1] == '"' and "\\" not in value:
                    constants.append({
                        "name": name,
                        "cName": "%s_%s_%s" % (self.type_prefix, snake(self.short(qualified)).upper(), snake(name).upper()),
                        "value": value[1:-1],
                        "doc": comment_text(member),
                    })
        if len(numbers) != 1 or numbers[0] not in C_SCALARS or numbers[0] == "bool":
            self.problem(record, qualified, "a handle is a class of one number")
            return None
        if read is None:
            readers = [text for kind, text in readers if kind == numbers[0]]
            if len(readers) != 1:
                self.problem(record, qualified, "a handle gives its number by a public field or by one const method")
                return None
            read = readers[0]
        constructible = make is not None  # the code of a user makes one from a number
        if make is None:
            maker = self.rules["abi"].get("handleMaker")
            if not maker:
                self.problem(record, qualified, "a handle is made from its number by a public constructor, or by "
                             "\"handleMaker\" of the rules")
                return None
            make = "%s::%s<%s>({id})" % (self.namespace, maker, qualified)
        name = self.short(qualified)
        return {
            "name": name,
            "cName": self.type_prefix + name,
            "cpp": qualified,
            "underlying": numbers[0],
            "constructible": constructible,
            "header": self.ast.header(record),
            "doc": comment_text(record),
            "constants": constants,
            "make": make,
            "read": read,
        }

    def list_of(self, item):
        """The list of such items: the type a call returns it as."""
        name = (LIST_WORDS.get(item["kind"]) or item.get("name") or item["class"]).replace(".", "") + "List"
        if name not in self.lists:
            self.lists[name] = {"name": name, "cName": self.type_prefix + name, "of": item}
        return name

    def record(self, qualified):
        """A structure whose public fields are what the border carries besides the plain kinds —
        texts, lists, values of classes, objects, functions — is a value of the library, found by
        its use: True, or the reason it is not one."""
        if qualified in self.record_cache:
            return self.record_cache[qualified]
        self.record_cache[qualified] = True  # a list of itself is a field of it
        result = self._record(qualified, self.ast.records[qualified])
        self.record_cache[qualified] = result
        if result is True:
            self.claim(qualified, self.ast.records[qualified])
            self.records.append(qualified)
        return result

    def _record(self, qualified, record):
        if record.get("bases"):
            return "it has a base class"
        scope = qualified.split("::")
        fields, constructors = 0, []
        for access, member in members_of(record):
            kind, name = member.get("kind"), member.get("name", "")
            if kind == "CXXConstructorDecl" and not member.get("isImplicit"):
                constructors.append(member)
            if kind in ("CXXMethodDecl", "CXXDestructorDecl") and member.get("virtual"):
                return "it has virtual methods"
            if kind != "FieldDecl":
                continue
            written = member.get("type", {}).get("qualType", "")
            if access != "public":
                return "its field '%s' is not public" % name
            if not name:
                return "it has an anonymous structure"
            if "[" in written:
                return "its field '%s' is an array" % name
            if member.get("isBitfield"):
                return "its field '%s' is a bit field" % name
            try:
                self.resolve(written, scope, "member")
            except Unsupported as error:
                return "its field '%s': %s" % (name, error)
            fields += 1
        if not fields:
            return "it has no fields"
        if constructors and not any(all("init" in p for p in parameters_of(c)) for c in constructors if not c.get("explicitlyDeleted")):
            return "it has no default constructor"
        return True

    def is_value(self, qualified):
        return qualified in self.values or self.record_cache.get(qualified) is True

    def plain(self, qualified):
        """A structure of public numbers, enums, handles and such structures: its description, or
        the reason it is not one."""
        if qualified in self.plain_cache:
            return self.plain_cache[qualified]
        self.plain_cache[qualified] = "it holds itself"
        record = self.ast.records[qualified]
        result = self._plain(qualified, record)
        self.plain_cache[qualified] = result
        if not isinstance(result, str):
            self.claim(qualified, record)
            self.structs[qualified] = result
        return result

    def _plain(self, qualified, record):
        if record.get("bases"):
            return "it has a base class"
        fields = []
        constructors = []
        scope = qualified.split("::")
        union = None  # the anonymous union declared just before the field that holds it
        for access, member in members_of(record):
            kind = member.get("kind")
            if kind == "CXXConstructorDecl" and not member.get("isImplicit"):
                constructors.append(member)
            if kind == "CXXRecordDecl" and not member.get("name") and member.get("completeDefinition"):
                union = member
            if kind != "FieldDecl":
                continue
            name = member.get("name", "")
            aliases = []
            if not name:
                # `union { float x, r, width; };` is one field with several names: the first
                # names it, the others are its other names.
                if not union or union.get("tagUsed") != "union":
                    return "it has an anonymous structure"
                parts = [part for part in union.get("inner", []) if part.get("kind") == "FieldDecl"]
                types = {part.get("type", {}).get("qualType", "") for part in parts}
                if not parts or len(types) != 1 or any(part.get("isBitfield") for part in parts):
                    return "it has a union of different types"
                name, aliases = parts[0].get("name", ""), [part.get("name", "") for part in parts[1:]]
                written, documented = types.pop(), parts[0]
            else:
                written, documented = member.get("type", {}).get("qualType", ""), member
            if access != "public":
                return "its field '%s' is not public" % name
            if member.get("isBitfield"):
                return "its field '%s' is a bit field" % name
            array = re.match(r"^(.+?) ?\[(\d+)\]$", written)
            try:
                if array:
                    # `float inverseInertia[9]`: the numbers lie in the structure, in C too.
                    item = self.resolve(array.group(1), scope, "field")
                    if item["kind"] not in C_SCALARS:
                        return "its field '%s' is an array of what is no number" % name
                    field_type = {"kind": "array", "of": item, "count": int(array.group(2)), "cpp": "c"}
                elif "[" in written:
                    return "its field '%s' is an array of arrays" % name
                else:
                    field_type = self.resolve(written, scope, "field")
            except Unsupported as error:
                return "its field '%s': %s" % (name, error)
            field = {"name": name, "type": field_type, "doc": comment_text(documented)}
            if aliases:
                field["aliases"] = aliases
            fields.append(field)
        if not fields:
            return "it has no fields"
        if constructors and not any(all("init" in p for p in parameters_of(c)) for c in constructors if not c.get("explicitlyDeleted")):
            return "it has no default constructor"
        name = self.short(qualified)
        scope, local = self.scope_of(qualified)
        return {
            "name": name,
            "cName": self.type_prefix + name,
            "cpp": qualified,
            "scope": scope,
            "local": local,
            "header": self.ast.header(record),
            "doc": comment_text(record),
            "default": "%s_%s_default" % (self.prefix, snake(name)),
            "fields": fields,
        }

    def enum(self, qualified):
        if qualified in self.enums:
            return self.enums[qualified]
        node = self.ast.enums[qualified]
        name = self.short(qualified)
        self.claim(qualified, node)
        underlying = SCALARS.get(node.get("fixedUnderlyingType", {}).get("qualType", "int"), "int32")
        cases, value = [], -1
        for child in node.get("inner", []):
            if child.get("kind") != "EnumConstantDecl":
                continue
            written = [c for c in child.get("inner", []) if c.get("kind") != "FullComment" and not c.get("kind", "").endswith("Attr")]
            # An enum without a type of its own has its values cast to the type it was given.
            written = [c["inner"][0] if c.get("kind") == "ImplicitCastExpr" and c.get("inner") else c for c in written]
            explicit = [c for c in written if c.get("kind") == "ConstantExpr" and "value" in c]
            if written and not explicit:
                # A value that is written and not read would be counted from the case before it.
                self.problem(child, "%s::%s" % (qualified, child["name"]), "this Clang does not print the value the case is given")
            value = int(explicit[0]["value"]) if explicit else value + 1
            cases.append({
                "name": child["name"],
                "cName": "%s_%s_%s" % (self.type_prefix, snake(name).upper(), snake(child["name"]).upper()),
                "value": value,
                "doc": comment_text(child),
            })
        scope, local = self.scope_of(qualified)
        description = {
            "name": name,
            "cName": self.type_prefix + name,
            "cpp": qualified,
            "scope": scope,
            "local": local,
            "underlying": underlying,
            "flags": qualified in self.ast.flag_enums,
            "open": qualified in self.open_enums,
            "header": self.ast.header(node),
            "doc": comment_text(node),
            "cases": cases,
        }
        self.enums[qualified] = description
        return description

    def by_reference(self, written, scope):
        """Whether a name written in `scope` is a class a reference to non-const reaches whole:
        an exported class of objects, an object the library lends, a part of one."""
        while "<" not in written:
            found = self.ast.find(written, scope) if "::" not in written else self.find_qualified(written, scope)
            if not found or found[0] != "alias":
                return bool(found) and found[0] == "record" and (
                    found[1] in self.objects or found[1] in self.borrowed or found[1] in self.parts)
            underlying, scope = self.ast.aliases[found[1]]
            written = split_type(underlying)[0]
        return False

    def taken(self, written, scope, role):
        """A parameter of an operation or of a callback -> (its description, "in" | "inout"). A
        reference to non-const is a place of the caller: the call reads it and writes it (the
        velocity of a damping, the hit of a ray, the payload a view fills)."""
        base, const, reference, pointer = split_type(written)
        if reference == "lvalue" and not const and not pointer and not self.by_reference(base, scope):
            return self.resolve(base, scope, "inout"), "inout"
        if role == "parameter" and pointer and not const and not reference and base not in ("void", "char") \
                and "<" not in base and not self.by_reference(base, scope):
            # `Error *error = nullptr`: a place the call writes, given by its address. In another
            # language the place is always there.
            try:
                described = self.resolve(base, scope, "inout")
            except LeftOut:
                raise
            except Unsupported:
                described = None
            if described and described["kind"] in PLAIN_KINDS and described["kind"] != "token":
                return dict(described, cpp="pointer"), "inout"
        if role == "callback" and reference == "rvalue" and not const and not pointer:
            # What the library hands over for good (`Response &&`) is, to a callback of another
            # language, what it is given for the call: a value, a list.
            return self.resolve(base, scope, role), "in"
        return self.resolve(written, scope, role), "in"

    def callback(self, function_type, lifetime, scope):
        opening = function_type.index("(")
        try:
            returns = self.resolve(function_type[:opening].strip(), scope, "result")
        except LeftOut:
            raise
        except Unsupported as error:
            raise Unsupported("what the callback returns: %s" % error)
        parameters = []
        for written in split_arguments(function_type[opening + 1 : function_type.rindex(")")]):
            if written == "void":
                continue
            parameters.append(self.taken(written, scope, "callback"))

        def word(described, access="in"):
            kind = described["kind"]
            if kind in ("object", "value", "borrowed"):
                text = described["class"]
            elif kind in ("enum", "struct", "handle", "list"):
                text = described["name"].replace(".", "")
            else:
                text = kind.capitalize()
            return text + ("Place" if access == "inout" else "")

        name = self.type_prefix + ("Scoped" if lifetime == "scoped" else "") + "".join(word(*parameter) for parameter in parameters)
        name += ("Returning" + word(returns) if returns["kind"] != "void" else "") + "Callback"
        if name not in self.callbacks:
            single_object = len(parameters) == 1 and parameters[0][0]["kind"] == "object"
            described = []
            c_parameters = [{"type": "void *", "name": "context"}]
            for index, (parameter, access) in enumerate(parameters):
                entry = {"name": "sender" if single_object else "argument%d" % (index + 1), "type": parameter}
                if access != "in":
                    entry["access"] = access
                described.append(entry)
                c_parameters.extend(self.lower_parameter(entry["name"], parameter, access))
            self.callbacks[name] = {
                "cName": name,
                "lifetime": lifetime,
                "parameters": described,
                "returns": returns,
                "c": {"returns": self.lower_type(returns, True), "parameters": c_parameters},
            }
        return name

    def on_worker(self, name):
        """The callback of the same signature that the library calls on a thread of its own: the
        work of a job. Another type than the one of the main thread — a language tells the two
        apart (a closure that may cross to a thread, one that may not)."""
        worker = self.type_prefix + "Worker" + name[len(self.type_prefix):]
        if worker not in self.callbacks:
            callback = self.callbacks[name]
            if callback["lifetime"] != "retained":
                raise Unsupported("a callback of a worker thread is kept by the library: taken by value")
            if callback["returns"]["kind"] != "void":
                raise Unsupported("a callback of a worker thread returns nothing here")
            self.callbacks[worker] = dict(callback, cName=worker, thread="worker")
        return worker

    # ---------------------------------------------------------------- the form in C

    def owner_of(self, part):
        """The class a part is reached through, to the object a caller holds: the part of a part
        is reached through the owner of the first."""
        seen = set()
        while part in self.part_owners and part not in seen:
            seen.add(part)
            part = self.part_owners[part][0]
        return part

    def lower_type(self, described, returned):
        """The type a value has in C: as a parameter, or as what a function returns."""
        kind = described["kind"]
        if described.get("library"):
            # A type of another library is the type of its C ABI.
            entries = self.imported[described["library"]]["enums" if kind == "enum" else "structs"]
            return entries[described["name"].split(".", 1)[1]]["cName"]
        if kind == "void":
            return "void"
        if kind in C_SCALARS:
            return C_SCALARS[kind]
        if kind == "token":
            return "void *"
        if kind in ("string", "list"):
            # A parameter is two: the bytes or the items, and their count.
            return self.type_prefix + (described["name"] if kind == "list" else "String") if returned else None
        if kind in ("enum", "struct", "handle"):
            return self.type_prefix + described["name"]
        if kind in ("object", "borrowed"):
            return self.type_prefix + described["class"] + " *"
        if kind == "part":
            return self.type_prefix + self.owner_of(described["class"]) + " *"
        if kind == "value":
            return self.type_prefix + described["class"] + " *" if returned else "const " + self.type_prefix + described["class"] + " *"
        if kind == "callback":
            return described["name"]
        raise Unsupported("no form in C for %s" % kind)

    def lower_item(self, item):
        """The items of a list a caller passes: the address of the first."""
        kind = item["kind"]
        if kind == "token":
            return "void *const *"
        if kind == "string":
            return "const %sString *" % self.type_prefix
        if kind == "object":
            return "%s%s *const *" % (self.type_prefix, item["class"])
        if kind == "value":
            return "const %s%s *const *" % (self.type_prefix, item["class"])
        return "const %s *" % self.lower_type(item, False)

    def lower_parameter(self, name, described, access="in"):
        c_name, kind = snake(name), described["kind"]
        if access == "inout":
            # The caller gives the place: it is read before the call and written after it. A
            # value of a class is the place itself.
            if kind == "value":
                return [{"type": self.type_prefix + described["class"] + " *", "name": c_name}]
            lowered = self.lower_type(described, False)
            return [{"type": lowered + "*" if lowered.endswith("*") else lowered + " *", "name": c_name}]
        if described.get("optional"):
            # Absent — null.
            return [{"type": "const %s *" % self.lower_type(described, False), "name": c_name}]
        if kind == "string":
            return [{"type": "const char *", "name": c_name}, {"type": "size_t", "name": c_name + "_length"}]
        if kind == "list":
            return [{"type": self.lower_item(described["of"]), "name": c_name}, {"type": "size_t", "name": c_name + "_count"}]
        return [{"type": self.lower_type(described, False), "name": c_name}]

    def lower(self, operation, owner):
        """The symbol's signature in C for an operation of `owner` (a class description or None)."""
        parameters = []
        if owner and not operation.get("static") and operation["role"] != "constructor":
            constant = "const " if operation.get("const") else ""
            if owner["kind"] == "struct":
                # A plain structure is its own value: a method that changes it is given its place.
                parameters.append({"type": owner["cName"] if constant else owner["cName"] + " *", "name": "self"})
            elif owner["kind"] == "part":
                parameters.append({"type": "%s%s%s *" % (constant, self.type_prefix, self.owner_of(owner["name"])), "name": "self"})
            else:
                parameters.append({"type": "%s%s *" % (constant, owner["cName"]), "name": "self"})
        for parameter in operation["parameters"]:
            parameters.extend(self.lower_parameter(parameter["name"], parameter["type"], parameter.get("access", "in")))
        if operation["role"] == "constructor":
            returns = owner["cName"] if owner["kind"] == "struct" else owner["cName"] + " *"
        elif operation["returns"].get("optional"):
            # What may be absent comes back as two: whether it is there, and — into a place of
            # the caller — what it is.
            if any(parameter["name"] == "result" for parameter in parameters):
                raise Unsupported("a result that may be absent is written into 'result', the name of a parameter here")
            parameters.append({"type": self.lower_type(operation["returns"], True) + " *", "name": "result"})
            returns = "bool"
        else:
            returns = self.lower_type(operation["returns"], True)
        return {"returns": returns, "parameters": parameters}

    # ---------------------------------------------------------------- members

    def excluded_by_rules(self, class_name, member, signature, with_const):
        """The entry of the rules that leaves the member out, if one does: it names the member
        (`View::layout`: every overload), or one overload by its parameters, with its const or
        without (`View::removeSubview(View *)`)."""
        stem = "%s::%s" % (class_name, member) if class_name else member
        names = {stem + suffix for suffix in ("", signature, with_const)}
        for entry in self.exclusions:
            if entry.get("member") in names:
                entry["used"] = True
                return entry
        return None

    def foreign_in(self, node):
        """The rule for the types of another library a member is written with (the vectors of the
        mathematics the C++ of the library uses), if it is written with one: such a member is of
        the C++ code, and what it does has a member written with the types of the library."""
        written = written_signature(node) + " " + (return_type_of(node) if node.get("kind") != "CXXConstructorDecl" else "")
        for entry in self.foreign:
            if re.search(r"(?<![A-Za-z0-9_:])%s" % re.escape(entry["prefix"]), written):
                return entry
        return None

    def left_out_in(self, node, scope):
        """The rule that leaves out a type a member is written with, if one does — whichever of
        its parameters has it, or its result: the member is left out with the type."""
        written = [parameter.get("type", {}).get("qualType", "") for parameter in parameters_of(node)]
        if node.get("kind") != "CXXConstructorDecl":
            written.append(return_type_of(node))
        for text in written:
            try:
                self.shape(text, scope, "parameter")
            except LeftOut as error:
                return error.entry
            except Unsupported:
                pass
        return None

    def operation(self, node, scope, role, name, owner_name):
        """A constructor, a method or a function as an operation; raises Unsupported."""
        parameters = []
        for index, parameter in enumerate(parameters_of(node)):
            parameter_name = parameter.get("name") or "argument%d" % (index + 1)
            written = parameter.get("type", {}).get("qualType", "")
            try:
                described, access = self.taken(written, scope, "parameter")
            except LeftOut:
                raise
            except Unsupported as error:
                raise Unsupported("the parameter '%s': %s" % (parameter_name, error))
            if described["kind"] == "object" and described["cpp"] == "shared":
                for rule in self.nullable:
                    if rule["member"] == self.member_name(node, name, owner_name) and rule.get("parameter") == parameter_name:
                        rule["used"] = True
                        described = dict(described, nullable=True)
            for rule in self.worker:
                if rule.get("member") == self.member_name(node, name, owner_name) and rule.get("parameter") == parameter_name:
                    rule["used"] = True
                    if described["kind"] != "callback":
                        raise Unsupported("the parameter '%s' is named a callback of a worker thread in the rules, and is no callback" % parameter_name)
                    described = dict(described, name=self.on_worker(described["name"]))
            entry = {"name": parameter_name, "type": described}
            if access != "in":
                entry["access"] = access
            default = default_of(parameter)
            if default is not None:
                entry["default"] = default
            parameters.append(entry)
        returns, place = {"kind": "void"}, False
        if role != "constructor":
            written = return_type_of(node)
            base, const, reference, pointer = split_type(written)
            try:
                if reference == "lvalue" and not const and not pointer and not self.by_reference(base, scope):
                    # A place of the library handed out by reference (the default appearance of a
                    # class): read by this operation and written by the one named `set…`.
                    returns, place = self.resolve(base, scope, "return"), True
                    if returns["kind"] not in PLAIN_KINDS and returns["kind"] != "value":
                        raise Unsupported("'%s' hands out by reference what is no plain value and no value of a class" % written)
                else:
                    returns = self.resolve(written, scope, "return")
            except LeftOut:
                raise
            except Unsupported as error:
                raise Unsupported("the result: %s" % error)
            if returns["kind"] == "object" and returns["cpp"] == "shared":
                for rule in self.nullable:
                    if rule["member"] == self.member_name(node, name, owner_name) and rule.get("result"):
                        rule["used"] = True
                        returns = dict(returns, nullable=True)
        return {
            "name": name,
            "role": role,
            "static": node.get("storageClass") == "static",
            "const": role == "method" and is_const(node),
            "parameters": parameters,
            "returns": returns,
            "doc": comment_text(node),
            "cpp": {"name": node.get("name", name), "signature": written_signature(node)},
            "_node": node,
            "_place": place,
        }

    @staticmethod
    def member_name(node, name, owner_name):
        """`Window::setRootView`: a member as the rules name it."""
        return "%s::%s" % (owner_name, node.get("name", name)) if owner_name else node.get("name", name)

    def assigning(self, operation):
        """The operation that writes the place another hands out by reference."""
        name = "set" + upper_first(operation["cpp"]["name"])
        return {
            "name": "set" + upper_first(operation["name"]),
            "role": operation["role"],
            "static": operation["static"],
            "const": False,
            "parameters": [dict(parameter) for parameter in operation["parameters"]] + [{"name": "value", "type": operation["returns"]}],
            "returns": {"kind": "void"},
            "doc": operation["doc"],
            "cpp": {"name": name, "signature": operation["cpp"]["signature"], "assign": operation["cpp"]["name"]},
            "_node": operation["_node"],
            "_place": False,
        }

    def field(self, operations, fields, member, scope, class_name):
        """A public field of a value: read by an operation of its name and written by `set…`."""
        name = member.get("name", "")
        qualified = "%s::%s" % ("::".join(scope), name)
        entry = self.excluded_by_rules(class_name, name, "", "")
        if entry:
            self.excluded.append({"member": qualified, "reason": entry["reason"]})
            return False
        written = member.get("type", {}).get("qualType", "")
        try:
            if "[" in written:
                raise Unsupported("an array ('%s') cannot be %s" % (written, PLACES["member"]))
            described = self.resolve(written, scope, "member")
        except LeftOut as error:
            self.excluded.append({"member": qualified, "reason": error.entry["reason"]})
            return False
        except Unsupported as error:
            self.problem(member, qualified, str(error))
            return False
        doc, getter = comment_text(member), None
        if described["kind"] != "callback":
            # A function a value holds is written and not read: what holds it calls it.
            getter = {
                "name": name, "role": "method", "static": False, "const": True, "parameters": [], "returns": described,
                "doc": doc, "cpp": {"name": name, "signature": "()", "field": name}, "_node": member, "_place": False,
            }
            operations.append(getter)
        setter = {
            "name": "set" + upper_first(name), "role": "method", "static": False, "const": False,
            "parameters": [{"name": "value", "type": described}], "returns": {"kind": "void"}, "doc": doc,
            "cpp": {"name": "set" + upper_first(name), "signature": "(%s)" % written, "field": name}, "_node": member, "_place": False,
        }
        operations.append(setter)
        fields.append({"name": name, "type": described, "doc": doc, "_getter": getter, "_setter": setter})
        return True

    def constant(self, constants, node, scope, owner_name):
        """A constant of a namespace or of a class: a datum the library never writes, read by a
        function of its name."""
        name = node.get("name", "")
        qualified = "::".join(scope + [name])
        entry = self.excluded_by_rules(owner_name, name, "", "")
        if entry:
            self.excluded.append({"member": qualified, "reason": entry["reason"]})
            return
        written = node.get("type", {}).get("qualType", "")
        try:
            if not split_type(written)[1]:
                raise Unsupported("'%s' is a variable a caller may write: give it a function that reads it and one "
                                  "that writes it" % written)
            described = self.resolve(written, scope, "return")
            if described["kind"] not in PLAIN_KINDS and described["kind"] not in ("string", "value"):
                raise Unsupported("%s ('%s') cannot be a constant" % (KIND_WORDS[described["kind"]], written))
            if described.get("optional"):
                raise Unsupported("a constant ('%s') is always there" % written)
        except LeftOut as error:
            self.excluded.append({"member": qualified, "reason": error.entry["reason"]})
            return
        except Unsupported as error:
            self.problem(node, qualified, str(error))
            return
        constants.append({"name": name, "type": described, "doc": comment_text(node), "cpp": {"name": name}})

    def finish_constants(self, constants, stem):
        """The symbol and the form in C of each constant: a function without parameters."""
        for constant in constants:
            constant["cName"] = "%s_%s" % (self.prefix, "_".join(part for part in (stem, snake(constant["name"])) if part))
            constant["c"] = {"returns": self.lower_type(constant["type"], True), "parameters": []}
        return constants

    def virtual_signatures(self, qualified):
        """The virtual methods a class has from the exported classes it derives from: (name,
        parameters, const). One of them declared again is the same operation."""
        result = set()
        for base in self.ast.bases_of(qualified):
            if base not in self.objects:
                continue
            for _, member in members_of(self.ast.records[base]):
                if member.get("kind") == "CXXMethodDecl" and member.get("virtual"):
                    result.add((member.get("name"), written_signature(member), is_const(member)))
        return result

    def describe_class(self, qualified, kind):
        """A class by what it is to a caller: an "object" held by reference, a "value" copied, a
        "struct" (plain: its fields are described by plain()), a "part" reached through its
        object, an object the library lends ("borrowed")."""
        record = self.ast.records.get(qualified)
        name = self.short(qualified)
        if not record:
            self.problems.append("%s: the class is named in the rules and is not declared in the headers" % qualified)
            return None
        scope = qualified.split("::")
        base = None
        direct = [split_type(b.get("type", {}).get("qualType", ""))[0] for b in record.get("bases", [])]
        direct = [found for found in (self.ast.find_record(b, scope[:-1]) for b in direct) if found]
        if kind == "object":
            # A class that is not exported next to the exported one is a protocol the class
            # answers: what it declares again of it are its own methods.
            exported = [b for b in direct if b in self.objects]
            if len(exported) > 1:
                self.problem(record, qualified, "it has several exported base classes: there is no rule for that")
            elif direct and not exported:
                self.problem(record, qualified, "its base class %s is not exported: name it in \"objects\" of the rules" % direct[0])
            base = self.short(exported[0]) if exported else None
        elif direct:
            self.problem(record, qualified, "a class that is no object has a base class: there is no rule for that")

        inherited_virtual = self.virtual_signatures(qualified) if kind == "object" else set()
        abstract = bool(record.get("definitionData", {}).get("isAbstract"))
        operations, constants, fields = [], [], []
        default = False  # a constructor without parameters is declared
        declared = False
        whole = True  # every field of it is described
        methods = set()  # (name, parameters) of the methods met
        for access, member in members_of(record):
            member_kind, member_name = member.get("kind"), member.get("name", "")
            if member_kind == "CXXConstructorDecl" and not member.get("isImplicit"):
                declared = True
            # What a class keeps for the classes derived from it is, of a class the code of a user
            # derives from, what that code calls: an operation of an object made from its methods.
            # (A virtual method of it is a method of the table: describe_protocol.)
            kept = access == "protected" and qualified in self.derived_from and member_kind == "CXXMethodDecl" \
                and not member.get("virtual") and not member.get("isImplicit") and member.get("storageClass") != "static"
            if access != "public" and not kept:
                continue
            if member_kind == "CXXConstructorDecl":
                parameters = parameters_of(member)
                if member.get("isImplicit") and parameters:
                    continue  # the copy and the move the compiler writes
                if len(parameters) == 1 and split_type(parameters[0].get("type", {}).get("qualType", ""))[0] in (name, qualified, scope[-1]):
                    continue  # a copy or a move
                if member.get("explicitlyDeleted") or abstract or kind in ("part", "borrowed"):
                    continue  # a part and an object the library lends are made by the library
                if not parameters:
                    default = True
                    if kind == "struct":
                        continue  # the value of a plain structure when nothing is said: its `default`
                self.member(operations, member, scope, "constructor", name, name, name)
            elif member_kind == "CXXMethodDecl":
                if member.get("isImplicit") or member_name.startswith("operator"):
                    continue
                if (member_name, written_signature(member), is_const(member)) in inherited_virtual:
                    continue  # declared by a class it derives from: the same operation
                if (member_name, written_signature(member)) in methods:
                    continue  # the same method for a const object and for one that is not: one operation
                methods.add((member_name, written_signature(member)))
                if member.get("explicitlyDeleted"):
                    self.problem(member, "%s::%s" % (qualified, member_name), "a deleted method: what a base class does, a class derived from it does too")
                    continue
                count = len(operations)
                self.member(operations, member, scope, "method", member_name, member_name, name)
                for operation in operations[count:] if kept else []:
                    operation["cpp"]["access"] = "protected"
                    operation["doc"] = "\n".join(part for part in (operation["doc"], KEPT % (name, name)) if part)
            elif member_kind == "VarDecl" and member.get("storageClass") == "static":
                self.constant(constants, member, scope, name)
            elif member_kind == "FieldDecl":
                if kind == "value":
                    whole = self.field(operations, fields, member, scope, name) and whole
                elif kind != "struct":
                    self.problem(member, "%s::%s" % (qualified, member_name), "a public field of an object: give it a getter and a setter")
            # Operators, conversions, aliases and friends are not operations: the general rules
            # of the README. A nested type is exported as a type, a template is left out by name.

        if kind == "value" and not default and not abstract and (
                not declared or any(all("init" in p for p in parameters_of(member)) and not member.get("explicitlyDeleted")
                                    for access, member in members_of(record)
                                    if access == "public" and member.get("kind") == "CXXConstructorDecl" and not member.get("isImplicit"))):
            # A value as the library makes it when nothing is said: the constructor the compiler
            # writes, or the declared one with all of its defaults.
            operations.insert(0, {
                "name": name, "role": "constructor", "static": False, "const": False, "parameters": [], "returns": {"kind": "void"},
                "doc": "", "cpp": {"name": name, "signature": "()"}, "_node": record, "_place": False,
            })
        # What hands out a part is not an operation: the part is reached through this class.
        parts = []
        for operation in [o for o in operations if o["returns"]["kind"] == "part"]:
            operations.remove(operation)
            part, accessor = operation["returns"]["class"], operation["cpp"]["name"]
            if operation["parameters"] or operation["static"]:
                self.problem(operation["_node"], "%s::%s" % (qualified, accessor), "a part is handed out by a method without parameters")
            elif self.part_owners.setdefault(part, (name, accessor)) != (name, accessor):
                self.problem(operation["_node"], "%s::%s" % (qualified, accessor),
                             "'%s' is handed out here and by %s::%s: a part has one way to it" % ((part,) + self.part_owners[part]))
            elif not any(found["class"] == part for found in parts):
                word = accessor[3:] if accessor.startswith("get") and accessor[3:4].isupper() else accessor
                parts.append({"name": lower_first(word), "class": part, "doc": operation["doc"], "cpp": {"name": accessor}})
        scope_name, local = self.scope_of(qualified)
        return {
            "name": name,
            "cName": self.type_prefix + name,
            "cpp": qualified,
            "kind": kind,
            "base": base,
            "scope": scope_name,
            "local": local,
            "header": self.ast.header(record),
            "doc": comment_text(record),
            "_qualified": qualified,
            "_operations": operations,
            "_constants": constants,
            "_fields": fields,
            "_parts": parts,
            "_whole": whole,
        }

    def is_namespace(self, record):
        """Whether a class is a namespace written as a class: static functions and constants,
        and nothing of an object."""
        if record.get("bases"):
            return False
        found = False
        for access, member in members_of(record):
            kind = member.get("kind")
            if kind == "FieldDecl":
                return False
            if kind == "CXXConstructorDecl" and not member.get("isImplicit") and not member.get("explicitlyDeleted"):
                return False
            if kind == "CXXMethodDecl" and not member.get("isImplicit"):
                if member.get("storageClass") != "static":
                    return False
                found = found or access == "public"
            if kind == "VarDecl" and access == "public":
                found = True
        return found

    def exported_here(self, node):
        """Whether a declaration is in a header the rules export."""
        return self.ast.header(node) in self.headers

    def describe_namespace(self, qualified):
        """A namespace of functions and constants, or a class that is one: every function of it
        is exported, as every public member of an exported class is."""
        relative = qualified[len(self.namespace) + 2 :]
        scope = qualified.split("::")
        record, declared = self.ast.records.get(qualified), self.ast.namespaces.get(qualified)
        operations, constants = [], []
        if record:
            for access, member in members_of(record):
                kind, name = member.get("kind"), member.get("name", "")
                if access != "public" or member.get("isImplicit") or member.get("explicitlyDeleted"):
                    continue
                if kind == "CXXMethodDecl" and member.get("storageClass") == "static":
                    self.member(operations, member, scope, "function", name, name, relative)
                elif kind == "VarDecl" and member.get("storageClass") == "static":
                    self.constant(constants, member, scope, relative)
                elif kind in ("CXXMethodDecl", "CXXConstructorDecl", "FieldDecl"):
                    self.problem(member, "%s::%s" % (qualified, name), "a member of an object, in a class that is a "
                                 "namespace of functions: name the class in \"objects\" or \"values\"")
        else:
            for node in self.ast.functions_in(qualified):
                name = node.get("name", "")
                if self.exported_here(node) and not node.get("explicitlyDeleted") and not name.startswith("operator"):
                    self.member(operations, node, scope, "function", name, name, relative)
            for node in self.ast.variables_in(qualified):
                if self.exported_here(node):
                    self.constant(constants, node, scope, relative)
            self.used_functions(operations, qualified, relative)
        name = self.short(qualified)
        self.name_operations(operations, snake(name))
        for operation in operations:
            for entry in self.any_thread:
                if entry.get("namespace") == relative or entry.get("member") == "%s::%s" % (relative, operation["cpp"]["name"]):
                    entry["used"] = True
                    operation["thread"] = "any"
            operation["cpp"]["name"] = "%s::%s" % (relative, operation["cpp"]["name"])
            if "assign" in operation["cpp"]:
                operation["cpp"]["assign"] = "%s::%s" % (relative, operation["cpp"]["assign"])
        for constant in constants:
            constant["cpp"]["name"] = "%s::%s" % (relative, constant["cpp"]["name"])
        node = record or declared
        return {
            "name": name,
            "cpp": qualified,
            "cPrefix": "%s_%s" % (self.prefix, snake(name)),
            "header": self.ast.header(node),
            "doc": comment_text(node),
            "constants": self.finish_constants(constants, snake(name)),
            "functions": [self.finish(operation, None) for operation in operations],
        }

    def used_functions(self, operations, qualified, relative):
        """The functions of a namespace the rules adopt that a using-declaration of an exported
        header brings into a namespace of the library (`using Fern::Net::errorName;`): functions
        of that namespace, written in the scope they are declared in."""
        for target, node in self.ast.usings.get(qualified, []):
            if not self.exported_here(node) or target.split("::")[0] not in self.adopted_roots:
                continue
            name = target.split("::")[-1]
            for function in self.ast.functions.get(target, []):
                if not function.get("explicitlyDeleted"):
                    self.member(operations, function, target.split("::")[:-1], "function", name, name, relative or None)

    def describe_protocol(self, qualified):
        """A class the code of a user derives from: its virtual methods are what the library
        calls. An object of it written in another language is a table of them, each called with
        the `self` the object was made with.

        Of a class of objects the description exports (a view) such an object is made by a
        function of the C ABI. A method is then given the object too, after `self` — what made
        the table keeps no reference to its object, which owns it —, a method the table leaves
        out is the one of the class itself, and that one is a function a method of the table
        may call (`base`). The table has the methods the exported classes derived from the class
        add too (`Control` to `View`), each said with its class (`class`): the library calls
        such a method of an object of that class alone."""
        record = self.ast.records.get(qualified)
        if not record:
            self.problems.append("%s: the protocol is named in the rules and is not declared in the headers" % qualified)
            return None
        name, methods = self.short(qualified), []
        exported = qualified in self.objects
        if self.ast.bases_of(qualified):
            self.problem(record, qualified, "a protocol with a base class: there is no rule for that")
        # An object is lent to its methods by what owns it (Lent of the adapter).
        lent = exported and any("enable_shared_from_this<" in base.get("type", {}).get("qualType", "")
                                for base in record.get("bases", []))
        stem = snake(name)
        if exported:
            constructors = [member for access, member in members_of(record)
                            if member.get("kind") == "CXXConstructorDecl" and not member.get("isImplicit")]
            if constructors and not any(access == "public" and not parameters_of(member) and not member.get("explicitlyDeleted")
                                        for access, member in members_of(record) if member.get("kind") == "CXXConstructorDecl"):
                self.problem(record, qualified, "an object made from a table of methods is made without arguments, and the "
                             "class declares no such constructor")
        seen = set()
        declared = [(qualified, access, member) for access, member in members_of(record)]
        for derived in [other for other in self.objects if exported and qualified in self.ast.bases_of(other)]:
            inherited = self.virtual_signatures(derived)
            declared += [(derived, access, member) for access, member in members_of(self.ast.records[derived])
                         if (member.get("name"), written_signature(member), is_const(member)) not in inherited]
        for declaring, access, member in declared:
            if member.get("kind") != "CXXMethodDecl" or not member.get("virtual") or access == "private":
                continue
            member_name, class_name = member.get("name", ""), self.short(declaring)
            object_name = lower_first(class_name) if lent else None
            owner = {"kind": "object", "name": class_name, "cName": self.type_prefix + class_name}
            where = "%s::%s%s" % (declaring, member_name, written_member(member))
            try:
                operation = self.operation(member, declaring.split("::"), "method", member_name, class_name)
                returns = operation["returns"]
                if member.get("pure") and declaring != qualified:
                    raise Unsupported("a class derived from %s that has no such method of its own" % name)
                if operation["_place"] or returns.get("optional") or \
                        (returns["kind"] not in PLAIN_KINDS and returns["kind"] not in TAKES["result"]):
                    raise Unsupported("the result: a method of a protocol returns nothing, a plain value, a text or an object")
                for parameter in operation["parameters"]:
                    described = parameter["type"]
                    if described.get("optional") or (described["kind"] not in PLAIN_KINDS and described["kind"] not in TAKES["callback"]):
                        raise Unsupported("the parameter '%s': %s cannot be %s" % (
                            parameter["name"], KIND_WORDS.get(described["kind"], described["kind"]), PLACES["callback"]))
                    if described["kind"] == "object" and described.get("cpp") != "reference":
                        raise Unsupported("the parameter '%s': a method of a protocol is given its objects by reference" % parameter["name"])
                    if parameter.get("access") and described.get("cpp") == "pointer":
                        raise Unsupported("the parameter '%s': a method of a protocol is given a place by reference" % parameter["name"])
                    if snake(parameter["name"]) in ("self", snake(object_name or "self")):
                        raise Unsupported("the parameter '%s' has the name of what every method of the table is given first" % parameter["name"])
                if member_name in seen:
                    raise Unsupported("a second virtual method of the name: a table has one entry for a name")
            except Unsupported as error:
                self.problem(member, where, str(error))
                continue
            seen.add(member_name)
            # The defaults of the parameters are of a call; the library calls a method with all of them.
            parameters = [{key: value for key, value in parameter.items() if key != "default"} for parameter in operation["parameters"]]
            c_parameters = [{"type": "void *", "name": "self"}]
            if object_name:
                c_parameters.append({"type": "%s *" % owner["cName"], "name": snake(object_name)})
            for parameter in parameters:
                c_parameters.extend(self.lower_parameter(parameter["name"], parameter["type"], parameter.get("access", "in")))
            method = {
                "name": member_name,
                "cName": snake(member_name),
                "parameters": parameters,
                "returns": returns,
                "doc": operation["doc"],
                "cpp": dict(operation["cpp"], const=is_const(member)),
                "c": {"returns": self.lower_type(returns, True), "parameters": c_parameters},
            }
            if exported:
                method["class"] = class_name
            if object_name:
                method["object"] = object_name
            if access == "protected":
                method["cpp"]["access"] = "protected"
            if member.get("pure"):
                # The class has no such method of its own: a table has to have it.
                method["pure"] = True
            elif exported:
                base = {
                    "name": "base" + upper_first(member_name),
                    "role": "method",
                    "static": False,
                    "const": is_const(member),
                    "parameters": parameters,
                    "returns": returns,
                    "doc": "\n".join(textwrap.wrap(BASE_OF % (member_name, class_name, class_name, class_name), 96)),
                    "cpp": {"name": "base" + upper_first(member_name), "signature": operation["cpp"]["signature"], "access": "protected"},
                    "cName": "%s_%s_base_%s" % (self.prefix, snake(class_name), snake(member_name)),
                }
                base["c"] = self.lower(base, owner)
                del base["role"]
                method["base"] = base
            methods.append(method)
        described = {
            "name": name,
            "cName": "%s%sMethods" % (self.type_prefix, name),
            "cpp": qualified,
            "header": self.ast.header(record),
            "doc": comment_text(record),
            "methods": methods,
        }
        if exported:
            described["class"] = name
            if lent:
                described["object"] = lower_first(name)
            described["create"] = "%s_%s_create_with_methods" % (self.prefix, stem)
            described["self"] = "%s_%s_methods_self" % (self.prefix, stem)
            if lent:
                # The same table laid over a class derived from the class: the next object the
                # thread makes, by a constructor of any of them, has its methods.
                described["begin"] = "%s_%s_begin_with_methods" % (self.prefix, stem)
                # An object of a language whose objects are counted may own an object of the
                # library (its peer): the next object of the class, or of a class derived from
                # it, the thread makes is made to be owned (`begin`), is given its peer
                # (`attach`) and asked for it (`object`); the peer lets it go (`destroy`).
                described["peer"] = {
                    "begin": "%s_%s_peer_begin" % (self.prefix, stem),
                    "attach": "%s_%s_peer_attach" % (self.prefix, stem),
                    "object": "%s_%s_peer_object" % (self.prefix, stem),
                    "destroy": "%s_%s_peer_destroy" % (self.prefix, stem),
                }
        return described

    def member(self, operations, node, scope, role, name, cpp_name, class_name):
        signature, member = written_signature(node), written_member(node)
        qualified = "%s::%s%s" % ("::".join(scope), cpp_name, member)
        entry = self.excluded_by_rules(class_name, cpp_name, signature, member) or self.foreign_in(node) \
            or self.left_out_in(node, scope)
        if entry:
            self.excluded.append({"member": qualified, "reason": entry["reason"]})
            return
        try:
            operation = self.operation(node, scope, role, name, class_name)
        except LeftOut as error:
            self.excluded.append({"member": qualified, "reason": error.entry["reason"]})
            return
        except Unsupported as error:
            self.problem(node, qualified, str(error))
            return
        operations.append(operation)
        if operation["_place"]:
            operations.append(self.assigning(operation))

    # ---------------------------------------------------------------- names and properties

    def name_operations(self, operations, stem):
        """The symbol of each operation. Of the overloads of a name the first declared keeps the
        plain symbol — one added after it changes none — and each of the others says what it
        takes that the first does not (`send_to(to, bytes)`, then `send_to_text(to, text)`); so
        does a method named as the constructors are (`create`). A constructor says all it takes
        (`create_with_x_y_width_height`), and so does an overload that takes nothing the first
        does not, or whose name is taken."""
        plain = {}  # the plain symbol -> the parameters of the overload that keeps it
        seen = set()
        for operation in operations:
            cpp = operation["cpp"]["name"]
            word = snake(cpp.replace("::", "_"))
            base = "%s_create" % stem if operation["role"] == "constructor" else "%s_%s" % (stem, word) if stem else word
            names = [p["name"] for p in operation["parameters"]]
            if base not in seen:
                plain[base] = set(names)
            else:
                every = [snake(name) for name in names] or ["plain"]
                own = [snake(name) for name in names if name not in plain[base]]
                joiner = "_with_" if operation["role"] == "constructor" else "_"
                said = base + joiner + "_".join(every if operation["role"] == "constructor" or not own else own)
                base = base + joiner + "_".join(every) if said in seen else said
            seen.add(base)
            operation["cName"] = "%s_%s" % (self.prefix, base)

    def properties(self, described):
        """Pairs the getters with the setters of a class: `setRotation(float)` and `getRotation()`
        are the property `rotation`, a field of a value is one, and so is a place of the class
        handed out by reference (`defaultAppearance()`). What is left stays a method."""
        operations = described["_operations"]
        properties, used = [], set()
        for static in (False, True):
            self.pair(operations, [o for o in operations if o["role"] == "method" and o["static"] == static], properties, used)
        order = {id(o): index for index, o in enumerate(operations)}
        properties.sort(key=lambda p: order[id(p["getter"])] if p["setter"] is None else min(order[id(p["getter"])], order[id(p["setter"])]))
        return properties, [o for o in operations if id(o) not in used]

    @staticmethod
    def pair(operations, methods, properties, used):
        by_name = {}
        for operation in methods:
            by_name.setdefault(operation["cpp"]["name"], []).append(operation)

        def reads(candidate):
            return (candidate["const"] or candidate["static"]) and not candidate["parameters"] and candidate["returns"]["kind"] != "void"

        def getter_for(base):
            for prefix in ("get", "is", ""):
                for candidate in by_name.get(prefix + base if prefix else lower_first(base), []):
                    if reads(candidate):
                        return candidate
            return None

        def same(left, right):
            return {k: v for k, v in left.items() if k != "cpp"} == {k: v for k, v in right.items() if k != "cpp"}

        for operation in methods:
            name = operation["cpp"]["name"]
            if not (name.startswith("set") and len(name) > 3 and name[3].isupper()):
                continue
            # Of the overloads of a setter the one that takes the value alone is the setter:
            # `setOn(bool)` writes `isOn`, and `setOn(bool, bool animated)` stays a method.
            if len(operation["parameters"]) != 1 or operation["returns"]["kind"] != "void":
                continue
            if operation["parameters"][0]["type"]["kind"] == "callback" or operation["parameters"][0].get("access"):
                continue
            getter = getter_for(name[3:])
            if getter is None or id(getter) in used or not same(getter["returns"], operation["parameters"][0]["type"]):
                continue
            used.update((id(getter), id(operation)))
            properties.append({
                "name": lower_first(name[3:]),
                "type": {k: v for k, v in getter["returns"].items() if k != "cpp"},
                "doc": operation["doc"] or getter["doc"],
                "getter": getter,
                "setter": operation,
            })
        for operation in methods:
            name = operation["cpp"]["name"]
            if id(operation) in used or not reads(operation):
                continue
            if "field" in operation["cpp"] and len(by_name[name]) == 1:
                # A field that is read and not written: there is no such field, but the rule is whole.
                used.add(id(operation))
                properties.append({"name": name, "type": {k: v for k, v in operation["returns"].items() if k != "cpp"},
                                   "doc": operation["doc"], "getter": operation, "setter": None})
                continue
            for prefix in ("get", "is"):
                if name.startswith(prefix) and len(name) > len(prefix) and name[len(prefix)].isupper() and len(by_name[name]) == 1:
                    used.add(id(operation))
                    properties.append({
                        "name": lower_first(name[len(prefix):]),
                        "type": {k: v for k, v in operation["returns"].items() if k != "cpp"},
                        "doc": operation["doc"],
                        "getter": operation,
                        "setter": None,
                    })
                    break

    # ---------------------------------------------------------------- the whole

    def finish(self, operation, owner):
        operation["c"] = self.lower(operation, owner)
        result = {key: value for key, value in operation.items() if not key.startswith("_") and key != "role"}
        return result

    def check_headers(self, directories):
        """Every header of the library is in the rules: exported, or left out with its reason. The
        library is what its include directories hold."""
        found = set()
        for directory in directories:
            for path, inner, files in os.walk(directory):
                for file in files:
                    if file.endswith((".hpp", ".h")):
                        found.add(os.path.relpath(os.path.join(path, file), directory).replace(os.sep, "/"))
        for header in sorted(self.headers - found):
            self.problems.append("%s: the header is exported by the rules and is in no include directory of the library "
                                 "(--library-directory)" % header)
        for header in sorted(found - self.headers):
            if not self.left_out_header(header):
                self.problems.append("%s: the header is a part of the library and the rules do not say it: list it in "
                                     "\"headers\", or leave it out in \"exclude\" with the reason" % header)

    def run(self, library_directories):
        rules = self.rules
        self.check_headers(library_directories)
        classes = []
        for kind, names in (("value", self.values), ("object", self.objects), ("borrowed", list(self.borrowed)), ("part", self.parts)):
            for qualified in names:
                described = self.describe_class(qualified, kind)
                if described:
                    classes.append(described)
        for qualified in self.parts:
            if self.short(qualified) not in self.part_owners:
                self.problems.append("%s: the part is named in the rules and no exported class hands it out" % qualified)

        # Every function and every constant the library declares at the top of its namespace, in
        # a header the rules export.
        functions, constants, root = [], [], [self.namespace]
        for node in self.ast.functions_in(self.namespace):
            name = node.get("name", "")
            if self.exported_here(node) and not node.get("explicitlyDeleted") and not name.startswith("operator"):
                self.member(functions, node, root, "function", name, name, None)
        for node in self.ast.variables_in(self.namespace):
            if self.exported_here(node):
                self.constant(constants, node, root, None)
        self.used_functions(functions, self.namespace, "")
        self.name_operations(functions, "")
        self.finish_constants(constants, "")

        protocols = [self.describe_protocol(self.qualify(name)) for name in rules.get("protocols", [])]
        named = set(self.objects) | set(self.values) | set(self.parts) | set(self.borrowed) | set(self.handles)
        named |= {self.qualify(name) for name in rules.get("protocols", [])}

        # The namespaces inside it: each with what it declares in an exported header.
        namespaces = {}
        for qualified in self.ast.namespaces:
            declared = self.ast.functions_in(qualified) + self.ast.variables_in(qualified)
            if any(self.exported_here(node) for node in declared) and not self.left_out(qualified):
                namespaces[qualified] = self.describe_namespace(qualified)

        # Every type an exported header declares where a caller reaches it is exported: named in
        # the rules, found by its use, or taken for what it is — a class that is a namespace, a
        # plain structure, a value of fields.
        declared = [qualified for qualified, record in self.ast.records.items()
                    if self.exported_here(record) and qualified not in self.ast.hidden]
        # A type of a namespace the rules adopt is exported where an alias of an exported header
        # gives it a name of the library (`using Response = Fern::Net::Response;`).
        for alias, node in self.ast.alias_nodes.items():
            target = self.qualify(alias)
            if self.exported_here(node) and target.split("::")[0] in self.adopted_roots and not self.left_out(alias):
                if target in self.ast.enums:
                    self.enum(target)
                elif target in self.ast.records and target not in declared:
                    declared.append(target)
        for qualified in declared:
            record = self.ast.records[qualified]
            if qualified in named:
                continue
            if qualified in self.structs or self.record_cache.get(qualified) is True or self.left_out(qualified):
                continue
            if self.is_namespace(record):
                namespaces[qualified] = self.describe_namespace(qualified)
                continue
            plain = self.plain(qualified)
            if isinstance(plain, str):
                value = self.record(qualified)
                if value is not True:
                    self.problem(record, qualified, "the header declares it and nothing exports it: it is no plain "
                                 "structure (%s) and no value of fields (%s). Name it in the rules (\"objects\", \"values\", "
                                 "\"handles\", \"parts\", \"borrowed\", \"protocols\"), or leave it out in \"exclude\" with "
                                 "the reason" % (plain, value))
        for qualified, node in self.ast.enums.items():
            if self.exported_here(node) and qualified not in self.ast.hidden and not self.left_out(qualified):
                self.enum(qualified)
        # A template has no form outside C++: the rules say what stands in its place.
        for qualified, node in [(qualified, node) for qualified, nodes in self.ast.templates.items() for node in nodes]:
            if not self.exported_here(node):
                continue
            owner, _, name = qualified[len(self.namespace) + 2 :].rpartition("::")
            # A function template is named as a function is: by its name, or by its parameters
            # where a function of the same name is exported.
            templated = [child for child in node.get("inner", []) if child.get("kind") in ("FunctionDecl", "CXXMethodDecl")]
            signature = written_signature(templated[0]) if templated else ""
            with_const = written_member(templated[0]) if templated else ""
            entry = self.left_out(qualified) or self.excluded_by_rules(owner or None, name, signature, with_const)
            if entry:
                if "member" in entry:
                    self.excluded.append({"member": qualified + signature, "reason": entry["reason"]})
            else:
                self.problem(node, qualified, "a template has no form outside C++: leave it out in \"exclude\", with the "
                             "reason — what a caller of another language uses in its place")

        # The values found by their use, and what the plain structures can do: describing one
        # may find another.
        members, done = {}, set()
        while True:
            values = [qualified for qualified in self.records if qualified not in done]
            structs = [qualified for qualified in self.structs if qualified not in members]
            if not values and not structs:
                break
            for qualified in values:
                done.add(qualified)
                described = self.describe_class(qualified, "value")
                if described:
                    described["_found"] = True
                    classes.append(described)
            for qualified in structs:
                members[qualified] = self.describe_class(qualified, "struct")

        by_name = {c["name"]: c for c in classes}
        # A base class comes before the classes that derive from it.
        ordered, placed = [], set()

        def place(described):
            if described["name"] in placed:
                return
            if described["base"] and described["base"] in by_name:
                place(by_name[described["base"]])
            placed.add(described["name"])
            ordered.append(described)

        for described in classes:
            place(described)

        def operations_of(described, entry):
            """The operations of a class or of a structure, named and lowered, into its entry."""
            stem = snake(described["name"])
            self.name_operations(described["_operations"], stem)
            properties, rest = self.properties(described)
            entry["constructors"] = [self.finish(o, entry) for o in rest if o["role"] == "constructor"]
            entry["properties"] = []
            for found in properties:
                entry["properties"].append({
                    "name": found["name"],
                    "type": found["type"],
                    "doc": found["doc"],
                    "getter": self.finish(found["getter"], entry),
                    "setter": self.finish(found["setter"], entry) if found["setter"] else None,
                })
            entry["methods"] = [self.finish(o, entry) for o in rest if o["role"] == "method"]

        out_classes = []
        named = {described["name"]: described for described in ordered}
        for described in ordered:
            stem, kind = snake(described["name"]), described["kind"]
            entry = {key: value for key, value in described.items() if not key.startswith("_")}
            entry["cPrefix"] = "%s_%s" % (self.prefix, stem)
            if kind == "value" and self.is_unique(described["_qualified"]):
                entry["unique"] = True
                entry["lifetime"] = {"release": "%s_%s_release" % (self.prefix, stem)}
            elif kind == "value":
                entry["lifetime"] = {
                    "copy": "%s_%s_copy" % (self.prefix, stem),
                    "release": "%s_%s_release" % (self.prefix, stem),
                }
            elif kind == "object" and not described["base"]:
                entry["lifetime"] = {
                    "retain": "%s_%s_retain" % (self.prefix, stem),
                    "release": "%s_%s_release" % (self.prefix, stem),
                    "className": "%s_%s_class_name" % (self.prefix, stem),
                    "identity": "%s_%s_identity" % (self.prefix, stem),
                }
            elif kind == "object":
                # A reference to the base class of all of them as one to this class, when the
                # object is of it: what a language without classes of its own asks by.
                root = described
                while root["base"]:
                    root = named[root["base"]]
                entry["cast"] = {"cName": "%s_%s_as_%s" % (self.prefix, snake(root["name"]), stem), "from": root["name"]}
            elif kind == "borrowed":
                entry["alive"] = self.borrowed[described["_qualified"]]["alive"]
            elif kind == "part" and described["name"] in self.part_owners:
                entry["owner"], entry["accessor"] = self.part_owners[described["name"]]
            entry["constants"] = self.finish_constants(described["_constants"], stem)
            operations_of(described, entry)
            entry["parts"] = described["_parts"]
            if kind == "value":
                # A value found by its use is its fields, all of them: a language may hold it as a
                # structure of its own. One the rules name keeps what is not a field to itself.
                entry["record"] = bool(described.get("_found")) and described["_whole"]
                entry["fields"] = [{
                    "name": field["name"],
                    "type": field["type"],
                    "doc": field["doc"],
                    "getter": field["_getter"]["cName"] if field["_getter"] else None,
                    "setter": field["_setter"]["cName"],
                } for field in described["_fields"]]
            out_classes.append(entry)

        for qualified, struct in self.structs.items():
            struct["kind"] = "struct"
            struct["cPrefix"] = "%s_%s" % (self.prefix, snake(struct["name"]))
            if members.get(qualified):
                struct["constants"] = self.finish_constants(members[qualified]["_constants"], snake(struct["name"]))
                operations_of(members[qualified], struct)
            else:
                struct["constants"], struct["constructors"], struct["properties"], struct["methods"] = [], [], [], []

        for entry in self.exclusions:
            name = entry.get("member") or entry.get("type") or entry.get("namespace") or entry.get("header")
            if not entry["used"]:
                self.problems.append("rules: the exclusion of '%s' leaves nothing out: nothing of that name is declared" % name)
            elif "member" not in entry:
                # What is left out whole is said once, whatever was declared in it.
                self.excluded.append({"member": name if "header" in entry else self.qualify(name), "reason": entry["reason"]})
        for entry in self.nullable:
            if not entry["used"]:
                what = "returns no object by std::shared_ptr" if entry.get("result") else \
                    "has no parameter '%s' that takes an object by std::shared_ptr" % entry.get("parameter")
                self.problems.append("rules: '%s' %s" % (entry["member"], what))
        for entry in self.any_thread:
            if not entry["used"] and (entry.get("member") or entry.get("namespace")):
                self.problems.append("rules: '%s' is said to be callable on any thread and is no function of a namespace "
                                     "the description has" % (entry.get("member") or entry.get("namespace")))
        for entry in self.worker:
            if not entry["used"] and entry.get("member"):
                self.problems.append("rules: '%s' has no parameter '%s': the callback of a worker thread named there is not declared" % (
                    entry["member"], entry.get("parameter")))
        # What a callback of a worker thread is given is used on that thread: a class of it is
        # free of the main thread, and a language that guards the main thread lets it be.
        by_class = {entry["name"]: entry for entry in out_classes}
        for callback in self.callbacks.values():
            if callback.get("thread") == "worker":
                for parameter in callback["parameters"]:
                    described = parameter["type"]["of"] if parameter["type"]["kind"] == "list" else parameter["type"]
                    if described.get("class") in by_class:
                        by_class[described["class"]]["thread"] = "any"

        described = {
            "format": FORMAT_VERSION,
            "library": rules["library"],
            "namespace": self.namespace,
            "abi": {
                "version": rules["abi"]["version"],
                "signature": "",
                "prefix": self.prefix,
                "typePrefix": self.type_prefix,
                "module": rules["abi"]["module"],
                "header": "%s/%s.h" % (rules["abi"]["module"], rules["abi"]["module"]),
            },
            "headers": list(rules["headers"]),
            "runtime": self.runtime(),
            "enums": list(self.enums.values()),
            "handles": list(self.handles.values()),
            "structs": list(self.structs.values()),
            "lists": list(self.lists.values()),
            "callbacks": list(self.callbacks.values()),
            "protocols": [protocol for protocol in protocols if protocol],
            "classes": out_classes,
            "namespaces": list(namespaces.values()),
            "imports": self.import_entries(),
            "constants": constants,
            "functions": [self.finish(f, None) for f in functions],
            "excluded": self.excluded,
        }
        # A callback is described where a type is read, and a member read may be left out after
        # that — or take the twin of a worker thread: what nothing takes is not of the API.
        taken = set()

        def note(node):
            if isinstance(node, dict):
                if node.get("kind") == "callback" and "name" in node:
                    taken.add(node["name"])
                for value in node.values():
                    note(value)
            elif isinstance(node, list):
                for value in node:
                    note(value)

        note({key: value for key, value in described.items() if key != "callbacks"})
        described["callbacks"] = [callback for callback in described["callbacks"] if callback["cName"] in taken]
        described["names"] = self.names_of_languages(described)
        self.check_symbols(described)
        described["abi"]["signature"] = signature_of(described)
        return described

    def names_of_languages(self, described):
        """What a language calls a member where the name the library gave it is not the one the
        programs of that language expect (the rules, "names": the language, then the member —
        `View::insertSubview`, or one overload by its parameters — and its name there, in the
        form the generator of the language reads). A member named there is one the description
        has: a name of nothing stops the build."""
        known = set()

        def note(owner, operations):
            for operation in operations:
                cpp = operation.get("cpp") or {}
                if cpp.get("name"):
                    stem = "%s::%s" % (owner, cpp["name"]) if owner else cpp["name"]
                    known.update((stem, stem + cpp.get("signature", "")))

        for entry in described["classes"] + described["structs"]:
            note(entry["name"], entry["constructors"] + entry["methods"])
            for found in entry["properties"]:
                note(entry["name"], [found["getter"]] + ([found["setter"]] if found.get("setter") else []))
        for protocol in described["protocols"]:
            for method in protocol["methods"]:
                if "class" in method:
                    note(method["class"], [method])
        for namespace in described["namespaces"]:
            note(namespace["name"], namespace["functions"])
        note(None, described["functions"])
        names = self.rules.get("names", {})
        for language in sorted(names):
            for member in sorted(names[language]):
                if member not in known:
                    self.problems.append("rules: the name of '%s' for %s names nothing the description has" % (member, language))
        return names

    def import_entries(self):
        """The types taken from other libraries, as their descriptions have them: what a
        generator needs to pass one — its form in C, its fields, its cases — and nothing it
        would declare. A name is said with its library (`PandaUI.Font`)."""
        result = []
        for description in self.imports.values():
            library, used = description["library"], self.imported.get(description["library"])
            if not used:
                continue

            def named(described):
                if described["kind"] in ("enum", "struct"):
                    return dict(described, name="%s.%s" % (library, described["name"]), library=library)
                return described

            enums = [{"name": "%s.%s" % (library, e["name"]), "library": library, "scope": e["scope"], "local": e["local"],
                      "cName": e["cName"], "cpp": e["cpp"], "underlying": e["underlying"], "flags": e["flags"], "open": e["open"],
                      "cases": [{"name": c["name"], "cName": c["cName"], "value": c["value"]} for c in e["cases"]]}
                     for e in used["enums"].values()]
            structs = [{"name": "%s.%s" % (library, s["name"]), "library": library, "scope": s["scope"], "local": s["local"],
                        "cName": s["cName"], "cpp": s["cpp"],
                        "fields": [{"name": f["name"], "type": named(f["type"])} for f in s["fields"]]}
                       for s in used["structs"].values()]
            result.append({
                "library": library,
                "namespace": description["namespace"],
                "module": description["abi"]["module"],
                "header": description["abi"]["header"],
                "signature": description["abi"]["signature"],
                "namespaces": [namespace["name"] for namespace in description["namespaces"]],
                "enums": sorted(enums, key=lambda entry: entry["name"]),
                "structs": sorted(structs, key=lambda entry: entry["name"]),
            })
        return result

    def runtime(self):
        """What every library has whatever its API — the conventions the version of the ABI
        counts: the string and the list a call returns, the error of a thread, the versions."""
        string, error = self.type_prefix + "String", self.type_prefix + "Error"
        codes = []
        for value, (name, doc) in enumerate(ERRORS):
            codes.append({"name": name, "cName": "%s_ERROR_%s" % (self.type_prefix, snake(name).upper()), "value": value, "doc": doc})
        return {
            "string": {"cName": string},
            "error": {"cName": error, "codes": codes},
            "functions": {
                "abiVersion": {"cName": self.prefix + "_abi_version", "c": {"returns": "uint32_t", "parameters": []}},
                "apiSignature": {"cName": self.prefix + "_api_signature", "c": {"returns": "const char *", "parameters": []}},
                "errorTake": {
                    "cName": self.prefix + "_error_take",
                    "c": {"returns": error, "parameters": [{"type": string + " *", "name": "message"}]},
                },
                "stringCreate": {
                    "cName": self.prefix + "_string_create",
                    "c": {"returns": string, "parameters": [{"type": "const char *", "name": "bytes"}, {"type": "size_t", "name": "length"}]},
                },
                "stringRelease": {
                    "cName": self.prefix + "_string_release",
                    "c": {"returns": "void", "parameters": [{"type": string, "name": "string"}]},
                },
                "listRelease": {
                    "cName": self.prefix + "_list_release",
                    "c": {"returns": "void", "parameters": [{"type": "void *", "name": "items"}]},
                },
            },
        }

    def check_symbols(self, described):
        seen = {}
        for symbol, _ in symbols_of(described):
            if symbol in seen:
                self.problems.append("the symbol %s names two operations: one of them needs another name" % symbol)
            seen[symbol] = True


def symbols_of(described):
    """Every function of the C ABI of a description: (symbol, its signature as one line)."""

    def line(name, c):
        parameters = ", ".join("%s %s" % (p["type"], p["name"]) for p in c["parameters"]) or "void"
        return "%s %s(%s)" % (c["returns"], name, parameters)

    prefix, types = described["abi"]["prefix"], described["abi"]["typePrefix"]
    for entry in described["runtime"]["functions"].values():
        yield entry["cName"], line(entry["cName"], entry["c"])
    for struct in described["structs"]:
        yield struct["default"], "%s %s(void)" % (struct["cName"], struct["default"])
        for operation in struct["constants"] + struct["constructors"] + struct["methods"]:
            yield operation["cName"], line(operation["cName"], operation["c"])
        for found in struct["properties"]:
            for accessor in (found["getter"], found["setter"]):
                if accessor:
                    yield accessor["cName"], line(accessor["cName"], accessor["c"])
    for described_class in described["classes"]:
        c_name = described_class["cName"]
        lifetime = described_class.get("lifetime", {})
        if "retain" in lifetime:
            yield lifetime["retain"], "%s * %s(const %s * self)" % (c_name, lifetime["retain"], c_name)
            yield lifetime["release"], "void %s(%s * self)" % (lifetime["release"], c_name)
            yield lifetime["className"], "const char * %s(const %s * self)" % (lifetime["className"], c_name)
            yield lifetime["identity"], "uint64_t %s(const %s * self)" % (lifetime["identity"], c_name)
        if "copy" in lifetime:
            yield lifetime["copy"], "%s * %s(const %s * self)" % (c_name, lifetime["copy"], c_name)
            yield lifetime["release"], "void %s(%s * self)" % (lifetime["release"], c_name)
        if "cast" in described_class:
            cast = described_class["cast"]
            yield cast["cName"], "%s * %s(%s%s * self)" % (c_name, cast["cName"], types, cast["from"])
        for operation in described_class["constants"] + described_class["constructors"] + described_class["methods"]:
            yield operation["cName"], line(operation["cName"], operation["c"])
        for found in described_class["properties"]:
            for accessor in (found["getter"], found["setter"]):
                if accessor:
                    yield accessor["cName"], line(accessor["cName"], accessor["c"])
    for protocol in described["protocols"]:
        if "create" in protocol:
            c_name = types + protocol["class"]
            yield protocol["create"], "%s * %s(const %s * methods, void * self, void (*release)(void * self))" % (
                c_name, protocol["create"], protocol["cName"])
            yield protocol["self"], "void * %s(const %s * self)" % (protocol["self"], c_name)
        if "begin" in protocol:
            yield protocol["begin"], "void %s(const %s * methods, void * self, void (*release)(void * self))" % (
                protocol["begin"], protocol["cName"])
        if "peer" in protocol:
            c_name, peer = types + protocol["class"], protocol["peer"]
            yield peer["begin"], "void %s(void)" % peer["begin"]
            yield peer["attach"], "void %s(%s * self, const %s * methods, void * peer, void (*retain)(void * peer), void (*release)(void * peer))" % (
                peer["attach"], c_name, protocol["cName"])
            yield peer["object"], "void * %s(const %s * self)" % (peer["object"], c_name)
            yield peer["destroy"], "void %s(%s * self)" % (peer["destroy"], c_name)
        for method in protocol["methods"]:
            if "base" in method:
                yield method["base"]["cName"], line(method["base"]["cName"], method["base"]["c"])
    for namespace in described["namespaces"]:
        for function in namespace["constants"] + namespace["functions"]:
            yield function["cName"], line(function["cName"], function["c"])
    for function in described["constants"] + described["functions"]:
        yield function["cName"], line(function["cName"], function["c"])


def signature_of(described):
    """The hash of everything a caller of the C ABI is compiled against: the functions with their
    signatures, the layout of the structures, the values of the enums, the callbacks. A library
    and the bindings made from another description differ in it."""
    lines = ["abi %d" % described["abi"]["version"]]
    lines.append("errors " + ",".join("%s=%d" % (code["cName"], code["value"]) for code in described["runtime"]["error"]["codes"]))
    for enum in described["enums"]:
        cases = ",".join("%s=%d" % (case["cName"], case["value"]) for case in enum["cases"])
        lines.append("enum %s:%s{%s}" % (enum["cName"], enum["underlying"], cases))
    for handle in described["handles"]:
        lines.append("handle %s:%s" % (handle["cName"], handle["underlying"]))
    for struct in described["structs"]:
        fields = ";".join("%s %s" % (json.dumps(field["type"], sort_keys=True), field["name"]) for field in struct["fields"])
        lines.append("struct %s{%s}" % (struct["cName"], fields))
    for listed in described["lists"]:
        lines.append("list %s:%s" % (listed["cName"], json.dumps(listed["of"], sort_keys=True)))
    for callback in described["callbacks"]:
        parameters = ",".join("%s %s" % (p["type"], p["name"]) for p in callback["c"]["parameters"])
        lines.append("callback %s:%s %s(%s)" % (callback["cName"], callback["lifetime"], callback["c"]["returns"], parameters))
    for protocol in described["protocols"]:
        methods = ";".join("%s %s(%s)" % (method["c"]["returns"], method["cName"],
                                          ",".join("%s %s" % (p["type"], p["name"]) for p in method["c"]["parameters"]))
                           for method in protocol["methods"])
        lines.append("protocol %s{%s}" % (protocol["cName"], methods))
    lines.extend(sorted(text for _, text in symbols_of(described)))
    return hashlib.sha256("\n".join(lines).encode("utf-8")).hexdigest()


def read_ast(arguments, rules, namespace):
    """The declarations of a namespace, as Clang prints them for the headers of the rules."""
    source = "".join('#include "%s"\n' % header for header in rules["headers"])
    command = [arguments.clang, "-x", "c++", "-std=" + arguments.std, "-fsyntax-only", "-fparse-all-comments"]
    command += ["-Xclang", "-ast-dump=json", "-Xclang", "-ast-dump-filter=" + namespace]
    for directory in arguments.library_directory + arguments.include:
        command += ["-I", directory]
    for definition in arguments.define:
        command += ["-D", definition]
    command += arguments.clang_argument
    command.append("-")
    try:
        result = subprocess.run(command, input=source.encode("utf-8"), stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    except OSError as error:
        sys.exit("extract.py: Clang was not started (%s): %s\nThe description of the API is read from the headers by "
                 "Clang; give one with --clang." % (arguments.clang, error))
    if result.returncode != 0:
        sys.stderr.write(result.stderr.decode("utf-8", "replace"))
        sys.exit("extract.py: Clang did not read the headers (%s)" % " ".join(command))
    text = result.stdout.decode("utf-8")
    decoder, position, roots = json.JSONDecoder(), 0, []
    while True:
        while position < len(text) and text[position].isspace():
            position += 1
        if position >= len(text):
            break
        node, position = decoder.raw_decode(text, position)
        roots.append(node)
    return roots


def read_rules(paths):
    """The rules of the library, with the lists the rules of its parts add to them."""
    rules = None
    for path in paths:
        with open(path, encoding="utf-8") as file:
            part = json.load(file)
        if rules is None:
            rules = part
            continue
        for key in part:
            if key == "names":
                for language, table in part[key].items():
                    rules.setdefault("names", {}).setdefault(language, {}).update(table)
                continue
            if key not in JOINED_RULES:
                sys.exit("extract.py: %s: \"%s\" is said by the rules of the library, not by those of a part of it" % (path, key))
            rules[key] = list(rules.get(key, [])) + list(part[key])
    return rules


def main():
    parser = argparse.ArgumentParser(description="Writes the description of the API of a library from its headers.")
    parser.add_argument("--rules", required=True, action="append",
                        help="what is exported and what is left out (rules.json); given again: the rules of a part "
                             "of the library, whose lists are added to those of the first")
    parser.add_argument("--output", required=True, help="the description to write (.api.json)")
    parser.add_argument("--library-directory", required=True, action="append",
                        help="an include directory the library's own public headers are in: every header there "
                             "is in the rules, exported or left out with its reason")
    parser.add_argument("-I", "--include", action="append", default=[],
                        help="an include directory the headers are read with: of the library, of what it stands on")
    parser.add_argument("--import", dest="imports", action="append", default=[],
                        help="the description of a library whose types this one takes as they are (the rules, "
                             "\"imports\")")
    parser.add_argument("-D", "--define", action="append", default=[], help="a definition the library is compiled with")
    parser.add_argument("--clang", default="clang++", help="the Clang that reads the headers")
    parser.add_argument("--std", default="c++20", help="the C++ standard of the library")
    parser.add_argument("--clang-argument", action="append", default=[], help="one more argument for Clang")
    arguments = parser.parse_args()

    rules = read_rules(arguments.rules)
    adopted = [entry["namespace"] for entry in rules.get("adopt", [])]
    roots = []
    for namespace in dict.fromkeys([rules["namespace"]] + [name.split("::")[0] for name in adopted]):
        roots += read_ast(arguments, rules, namespace)
    ast = Ast(roots, rules["namespace"], arguments.library_directory + arguments.include, adopted)
    imports = {}
    for path in arguments.imports:
        with open(path, encoding="utf-8") as file:
            description = json.load(file)
        imports[description["namespace"]] = description
    for name in rules.get("imports", []):
        if name not in [description["library"] for description in imports.values()]:
            sys.exit("extract.py: the rules import the library %s, and no description of it is given (--import)" % name)
    extractor = Extractor(ast, rules, imports)
    described = extractor.run(arguments.library_directory)
    if extractor.problems:
        for problem in extractor.problems:
            sys.stderr.write(problem + "\n")
        sys.exit("extract.py: %d member(s) of the exported API have no rule. %s" % (len(extractor.problems), ADVICE))
    text = json.dumps(described, indent=2, ensure_ascii=False) + "\n"
    os.makedirs(os.path.dirname(os.path.abspath(arguments.output)), exist_ok=True)
    with open(arguments.output, "w", encoding="utf-8", newline="\n") as file:
        file.write(text)


if __name__ == "__main__":
    main()
