#!/usr/bin/env python3
"""Reads the public headers of a library through Clang and writes the description of its API.

    extract.py --rules rules.json --output PandaUI.api.json -I <include dir>... [--clang clang++]

The description is what every generator of bindings reads instead of the headers: the adapter to
C (bindings/c/generate.py) and one generator per language (bindings/swift/generate.py). It names
the types, the properties and the calls of the library, the symbol and the signature each of them
has in C, who owns what crosses the border and how long a callback lives. It is the same text for
the same headers and rules: no paths of the machine, no dates, the order of the headers.

The rules (rules.json) say which classes and functions are exported and which members are left
out, each with its reason. Everything public of an exported class is either carried by a rule for
its types, left out by a general rule (README, "What is exported") or named in the rules; a member
that is none of these stops the extraction with its name and the reason. Only the Python standard
library and a Clang that prints its AST as JSON are needed.
"""

import argparse
import hashlib
import json
import os
import re
import subprocess
import sys

FORMAT_VERSION = 1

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
    "size_t": "uint64",
    "std::size_t": "uint64",
    "int8_t": "int8",
    "uint8_t": "uint8",
    "int16_t": "int16",
    "uint16_t": "uint16",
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
    "float32": "float",
    "float64": "double",
}

STRINGS = {"std::string", "std::string_view"}

# Why a call of the C ABI did not do its work: the codes of the conventions, in their order.
ERRORS = [
    ("None", "No call of the thread has failed since its error was taken."),
    ("NullArgument", "A reference or a string that has to be there is null."),
    ("InvalidArgument", "A value is none of its type: a number that is no case of its enum, a reference to an object of another class."),
    ("Unavailable", "The class of the object does not have the operation, though its base class does."),
    ("Failed", "The library did not do it: it threw, or gave no object where it promises one. The message says which."),
]

ADVICE = "Give its type a rule (bindings/api/extract.py) or leave the member out in the rules, with the reason."


class Unsupported(Exception):
    """A type no rule carries: the reason, in words a person reads."""


def snake(name):
    """setAccessibilityId -> set_accessibility_id, ResizeEW -> resize_ew, IBeam -> i_beam."""
    out = []
    for index, char in enumerate(name):
        if char.isupper():
            before = name[index - 1] if index else ""
            after = name[index + 1] if index + 1 < len(name) else ""
            if index and (before.islower() or before.isdigit() or (before.isupper() and after.islower())):
                out.append("_")
            out.append(char.lower())
        else:
            out.append(char)
    return "".join(out)


def lower_first(name):
    return name[:1].lower() + name[1:]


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
            text = "\n".join(line[1:] if line.startswith(" ") else line for line in lines).strip()
            if text:
                paragraphs.append(text)
        return "\n\n".join(paragraphs)
    return ""


class Ast:
    """What Clang says of the headers: the declarations of one namespace, by qualified name."""

    def __init__(self, roots, namespace, include_directories):
        self.namespace = namespace
        self.include_directories = [os.path.realpath(directory) for directory in include_directories]
        self.records = {}  # qualified name -> the definition of a class or a struct
        self.enums = {}  # qualified name -> EnumDecl
        self.aliases = {}  # qualified name -> (the type as written, the scope it was written in)
        self.functions = {}  # qualified name -> [FunctionDecl]
        self.flag_enums = set()  # the enums with an operator| of their own
        self._file = ""
        self._line = 0
        self._own = re.compile(r"(?<![A-Za-z0-9_:])%s::" % re.escape(namespace))
        for root in roots:
            self._spell(root)
            self._locate(root)
        for root in roots:
            if root.get("kind") == "NamespaceDecl" and root.get("name") == namespace:
                self._scan(root, [namespace])

    # A type is read as Clang prints it, and one version of Clang prints with the namespace of
    # the library what another prints as it is written (`Color PandaUI::Theme::*`, `Color
    # Theme::*`). The description is the same text whichever Clang read the headers: the
    # namespace is taken out of every type once, before anything reads one.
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

    def _scan(self, node, scope):
        for child in node.get("inner", []):
            kind, name = child.get("kind"), child.get("name")
            if kind == "NamespaceDecl" and name:
                self._scan(child, scope + [name])
            elif kind == "CXXRecordDecl" and name and not child.get("isImplicit"):
                if child.get("completeDefinition"):
                    self.records["::".join(scope + [name])] = child
                    self._scan(child, scope + [name])
            elif kind == "EnumDecl" and name:
                self.enums["::".join(scope + [name])] = child
            elif kind in ("TypeAliasDecl", "TypedefDecl") and name:
                self.aliases["::".join(scope + [name])] = (child.get("type", {}).get("qualType", ""), list(scope))
            elif kind == "FunctionDecl" and name and node.get("kind") == "NamespaceDecl":
                self.functions.setdefault("::".join(scope + [name]), []).append(child)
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
            qualified = "::".join(candidate_scope + [name])
            if qualified in self.aliases:
                return "alias", qualified
            if qualified in self.enums:
                return "enum", qualified
            if qualified in self.records:
                return "record", qualified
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
    if kind == "CXXConstructExpr" and not [c for c in node.get("inner", []) if c.get("kind") != "CXXDefaultArgExpr"]:
        return {"kind": "empty"}
    # Any other expression is not carried: the parameter is required in the other languages.
    return {"kind": "expression"}


class Extractor:
    def __init__(self, ast, rules):
        self.ast = ast
        self.rules = rules
        self.namespace = rules["namespace"]
        self.prefix = rules["abi"]["prefix"]
        self.type_prefix = rules["abi"]["typePrefix"]
        self.objects = [self.qualify(name) for name in rules.get("objects", [])]
        self.values = [self.qualify(name) for name in rules.get("values", [])]
        self.open_enums = {self.qualify(name) for name in rules.get("openEnums", [])}
        self.exclusions = [dict(entry, used=False) for entry in rules.get("exclude", [])]
        self.problems = []
        self.enums = {}  # qualified -> description, in the order they were first met
        self.structs = {}
        self.callbacks = {}
        self.plain_cache = {}
        self.excluded = []

    def qualify(self, name):
        return name if name.startswith(self.namespace + "::") else self.namespace + "::" + name

    def short(self, qualified):
        """PandaUI::Length::Unit -> LengthUnit: the name of a type in the description."""
        return "".join(qualified.split("::")[1:])

    def c_type_name(self, qualified):
        return self.type_prefix + self.short(qualified)

    def problem(self, node, what, reason):
        self.problems.append("%s: %s: %s" % (self.ast.where(node), what, reason))

    # ---------------------------------------------------------------- types

    def resolve(self, written, scope, role):
        """A type as written in `scope` -> its description; `role` is where it stands:
        "parameter", "return", "field" or "callback"."""
        base, const, reference, pointer = split_type(written)
        if base == "void" and not pointer and not reference:
            if role != "return":
                raise Unsupported("'void' is no type of a value")
            return {"kind": "void"}
        if base in SCALARS:
            if pointer or (reference and not const):
                raise Unsupported("'%s' hands a number out by address: a result comes back as the return value" % written)
            return {"kind": SCALARS[base]}
        if base in STRINGS:
            if pointer or (reference and not const):
                raise Unsupported("'%s' hands a string out by address: a result comes back as the return value" % written)
            if role == "field":
                raise Unsupported("a string is not a field of a plain structure")
            return {"kind": "string"}
        if "<" in base and base.endswith(">"):
            return self.resolve_template(base, const, reference, pointer, scope, role, written)
        if base.endswith("::*") or "::*" in base:
            raise Unsupported("'%s' is a pointer to a member: it has no form in C" % written)
        found = self.ast.find(base, scope) if "::" not in base else self.find_qualified(base, scope)
        if not found:
            raise Unsupported("the type '%s' is not a type of %s the rules know" % (written, self.namespace))
        kind, qualified = found
        if kind == "alias":
            underlying, alias_scope = self.ast.aliases[qualified]
            composed = ("const " if const else "") + underlying + (" *" if pointer else "")
            composed += {"lvalue": " &", "rvalue": " &&", None: ""}[reference]
            return self.resolve(composed, alias_scope, role)
        if kind == "enum":
            if pointer or (reference and not const):
                raise Unsupported("'%s' hands a value out by address" % written)
            return {"kind": "enum", "name": self.enum(qualified)["name"]}
        return self.resolve_record(qualified, const, reference, pointer, role, written)

    def find_qualified(self, base, scope):
        parts = base.split("::")
        if parts[0] == self.namespace:
            parts = parts[1:]
        first = self.ast.find(parts[0], scope)
        if not first:
            return None
        qualified = "::".join([first[1]] + parts[1:])
        for kind, table in (("alias", self.ast.aliases), ("enum", self.ast.enums), ("record", self.ast.records)):
            if qualified in table:
                return kind, qualified
        return None

    def resolve_template(self, base, const, reference, pointer, scope, role, written):
        name, arguments = base[: base.index("<")], base[base.index("<") + 1 : -1]
        if name == "std::shared_ptr":
            if pointer or (reference and not const):
                raise Unsupported("'%s' hands an object out by address" % written)
            inner, _, _, _ = split_type(arguments)
            found = self.ast.find(inner, scope) if "::" not in inner else self.find_qualified(inner, scope)
            if not found or found[0] != "record" or found[1] not in self.objects:
                raise Unsupported("'%s' holds the class '%s', which is not exported: name it in \"objects\" of the rules" % (written, inner))
            if role in ("field", "callback"):
                raise Unsupported("'%s' is not passed here" % written)
            return {"kind": "object", "class": self.short(found[1]), "nullable": False, "cpp": "shared"}
        if name == "std::function":
            if role != "parameter":
                raise Unsupported("a function is passed only as a parameter")
            if pointer or reference == "rvalue" or (reference and not const):
                raise Unsupported("'%s': a callback is taken by value (kept) or by a reference to const (called at once)" % written)
            lifetime = "scoped" if reference else "retained"
            return {"kind": "callback", "name": self.callback(arguments, lifetime, scope)}
        raise Unsupported("'%s' is a %s: there is no rule for it" % (written, name))

    def resolve_record(self, qualified, const, reference, pointer, role, written):
        if qualified in self.objects:
            if role == "field":
                raise Unsupported("an object is not a field of a plain structure")
            if pointer:
                if role == "callback":
                    raise Unsupported("'%s': a callback is given its objects by reference" % written)
                return {"kind": "object", "class": self.short(qualified), "nullable": True, "cpp": "pointer"}
            if reference == "lvalue":
                if role == "return":
                    raise Unsupported("'%s' hands out a part of the object by reference" % written)
                return {"kind": "object", "class": self.short(qualified), "nullable": False, "cpp": "reference"}
            raise Unsupported("'%s': an object is passed as std::shared_ptr, a reference or a pointer, never copied" % written)
        if qualified in self.values:
            if pointer or (reference and not const):
                raise Unsupported("'%s' hands a value out by address" % written)
            if role == "field":
                raise Unsupported("a value of the class '%s' is not a field of a plain structure" % self.short(qualified))
            return {"kind": "value", "class": self.short(qualified)}
        reason = self.plain(qualified)
        if isinstance(reason, str):
            raise Unsupported("'%s' is not exported and is no plain structure: %s" % (written, reason))
        if pointer or (reference and not const):
            raise Unsupported("'%s' hands a structure out by address: a result comes back as the return value" % written)
        return {"kind": "struct", "name": reason["name"]}

    def plain(self, qualified):
        """A structure of public numbers, enums and such structures: its description, or the
        reason it is not one."""
        if qualified in self.plain_cache:
            return self.plain_cache[qualified]
        self.plain_cache[qualified] = "it holds itself"
        record = self.ast.records[qualified]
        result = self._plain(qualified, record)
        self.plain_cache[qualified] = result
        if not isinstance(result, str):
            self.structs[qualified] = result
        return result

    def _plain(self, qualified, record):
        if record.get("bases"):
            return "it has a base class"
        fields = []
        constructors = []
        scope = qualified.split("::")
        for access, member in members_of(record):
            kind = member.get("kind")
            if kind == "CXXConstructorDecl" and not member.get("isImplicit"):
                constructors.append(member)
            if kind != "FieldDecl":
                continue
            name = member.get("name", "")
            if access != "public":
                return "its field '%s' is not public" % name
            written = member.get("type", {}).get("qualType", "")
            if "[" in written:
                return "its field '%s' is an array" % name
            if member.get("isBitfield"):
                return "its field '%s' is a bit field" % name
            try:
                field_type = self.resolve(written, scope, "field")
            except Unsupported as error:
                return "its field '%s': %s" % (name, error)
            fields.append({"name": name, "type": field_type, "doc": comment_text(member)})
        if not fields:
            return "it has no fields"
        if constructors and not any(all("init" in p for p in parameters_of(c)) for c in constructors if not c.get("explicitlyDeleted")):
            return "it has no default constructor"
        name = self.short(qualified)
        return {
            "name": name,
            "cName": self.type_prefix + name,
            "cpp": qualified,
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
        underlying = SCALARS.get(node.get("fixedUnderlyingType", {}).get("qualType", "int"), "int32")
        cases, value = [], -1
        for child in node.get("inner", []):
            if child.get("kind") != "EnumConstantDecl":
                continue
            written = [c for c in child.get("inner", []) if c.get("kind") != "FullComment" and not c.get("kind", "").endswith("Attr")]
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
        description = {
            "name": name,
            "cName": self.type_prefix + name,
            "cpp": qualified,
            "underlying": underlying,
            "flags": qualified in self.ast.flag_enums,
            "open": qualified in self.open_enums,
            "header": self.ast.header(node),
            "doc": comment_text(node),
            "cases": cases,
        }
        self.enums[qualified] = description
        return description

    def callback(self, function_type, lifetime, scope):
        opening = function_type.index("(")
        result = function_type[:opening].strip()
        if result != "void":
            raise Unsupported("a callback that returns '%s': a callback returns nothing" % result)
        parameters = []
        for written in split_arguments(function_type[opening + 1 : function_type.rindex(")")]):
            if written == "void":
                continue
            parameters.append(self.resolve(written, scope, "callback"))
        words = []
        for parameter in parameters:
            if parameter["kind"] == "object":
                words.append(parameter["class"])
            elif parameter["kind"] in ("enum", "struct"):
                words.append(parameter["name"])
            else:
                words.append(parameter["kind"].capitalize())
        name = self.type_prefix + ("Scoped" if lifetime == "scoped" else "") + "".join(words) + "Callback"
        if name not in self.callbacks:
            single_object = len(parameters) == 1 and parameters[0]["kind"] == "object"
            described = []
            for index, parameter in enumerate(parameters):
                described.append({"name": "sender" if single_object else "argument%d" % (index + 1), "type": parameter})
            c_parameters = [{"type": "void *", "name": "context"}]
            for parameter in described:
                c_parameters.extend(self.lower_parameter(parameter["name"], parameter["type"], False))
            self.callbacks[name] = {
                "cName": name,
                "lifetime": lifetime,
                "parameters": described,
                "c": {"parameters": c_parameters},
            }
        return name

    # ---------------------------------------------------------------- the form in C

    def lower_type(self, described, returned):
        """The type a value has in C: as a parameter, or as what a function returns."""
        kind = described["kind"]
        if kind == "void":
            return "void"
        if kind in C_SCALARS:
            return C_SCALARS[kind]
        if kind == "string":
            return self.type_prefix + "String" if returned else None  # a parameter is two: the bytes and their count
        if kind in ("enum", "struct"):
            return self.type_prefix + described["name"]
        if kind == "object":
            return self.type_prefix + described["class"] + " *"
        if kind == "value":
            return self.type_prefix + described["class"] + " *" if returned else "const " + self.type_prefix + described["class"] + " *"
        if kind == "callback":
            return described["name"]
        raise Unsupported("no form in C for %s" % kind)

    def lower_parameter(self, name, described, in_struct):
        c_name = snake(name)
        if described["kind"] == "string":
            return [{"type": "const char *", "name": c_name}, {"type": "size_t", "name": c_name + "_length"}]
        return [{"type": self.lower_type(described, False), "name": c_name}]

    def lower(self, operation, owner):
        """The symbol's signature in C for an operation of `owner` (a class description or None)."""
        parameters = []
        if owner and not operation.get("static") and operation["role"] != "constructor":
            constant = "const " if operation.get("const") else ""
            parameters.append({"type": "%s%s *" % (constant, owner["cName"]), "name": "self"})
        for parameter in operation["parameters"]:
            parameters.extend(self.lower_parameter(parameter["name"], parameter["type"], False))
        if operation["role"] == "constructor":
            returns = owner["cName"] + " *"
        else:
            returns = self.lower_type(operation["returns"], True)
        return {"returns": returns, "parameters": parameters}

    # ---------------------------------------------------------------- members

    def excluded_by_rules(self, class_name, member, signature, with_const):
        """The entry of the rules that leaves the member out, if one does: it names the member
        (`View::layout`: every overload), or one overload by its parameters, with its const or
        without (`View::removeSubview(View *)`)."""
        names = {"%s::%s%s" % (class_name, member, suffix) for suffix in ("", signature, with_const)}
        for entry in self.exclusions:
            if entry["member"] in names:
                entry["used"] = True
                return entry
        return None

    def operation(self, node, scope, role, name, owner_name):
        """A constructor, a method or a function as an operation; raises Unsupported."""
        parameters = []
        for index, parameter in enumerate(parameters_of(node)):
            parameter_name = parameter.get("name") or "argument%d" % (index + 1)
            try:
                described = self.resolve(parameter.get("type", {}).get("qualType", ""), scope, "parameter")
            except Unsupported as error:
                raise Unsupported("the parameter '%s': %s" % (parameter_name, error))
            entry = {"name": parameter_name, "type": described}
            default = default_of(parameter)
            if default is not None:
                entry["default"] = default
            parameters.append(entry)
        returns = {"kind": "void"}
        if role != "constructor":
            try:
                returns = self.resolve(return_type_of(node), scope, "return")
            except Unsupported as error:
                raise Unsupported("the result: %s" % error)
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
        }

    def virtual_signatures(self, qualified):
        """The virtual methods a class has from its base classes: (name, parameters, const)."""
        result = set()
        for base in self.ast.bases_of(qualified):
            for _, member in members_of(self.ast.records[base]):
                if member.get("kind") == "CXXMethodDecl" and member.get("virtual"):
                    result.add((member.get("name"), written_signature(member), is_const(member)))
        return result

    def describe_class(self, qualified, kind):
        record = self.ast.records.get(qualified)
        name = self.short(qualified)
        if not record:
            self.problems.append("%s: the class is named in the rules and is not declared in the headers" % qualified)
            return None
        scope = qualified.split("::")
        bases = self.ast.bases_of(qualified)
        base = None
        if kind == "object":
            exported = [b for b in bases[:1] if b in self.objects]
            if bases and not exported:
                self.problem(record, qualified, "its base class %s is not exported: name it in \"objects\" of the rules" % bases[0])
            base = self.short(exported[0]) if exported else None
            direct = [split_type(b.get("type", {}).get("qualType", ""))[0] for b in record.get("bases", [])]
            direct = [b for b in direct if self.ast.find_record(b, scope[:-1])]
            if len(direct) > 1:
                self.problem(record, qualified, "it has several base classes of %s: there is no rule for that" % self.namespace)
        elif bases:
            self.problem(record, qualified, "a value class with a base class: there is no rule for that")

        inherited_virtual = self.virtual_signatures(qualified)
        abstract = bool(record.get("definitionData", {}).get("isAbstract"))
        operations, constants, deleted = [], [], []
        for access, member in members_of(record):
            member_kind, member_name = member.get("kind"), member.get("name", "")
            if access != "public":
                continue
            if member_kind == "CXXConstructorDecl":
                parameters = parameters_of(member)
                if member.get("isImplicit") and parameters:
                    continue  # the copy and the move the compiler writes
                if len(parameters) == 1 and split_type(parameters[0].get("type", {}).get("qualType", ""))[0] in (name, qualified):
                    continue  # a copy or a move
                if member.get("explicitlyDeleted") or abstract:
                    continue
                self.member(operations, member, scope, "constructor", name, name, name)
            elif member_kind == "CXXMethodDecl":
                if member.get("isImplicit") or member_name.startswith("operator"):
                    continue
                signature = (member_name, written_signature(member), is_const(member))
                overrides = any(c.get("kind") in ("OverrideAttr", "FinalAttr") for c in member.get("inner", []))
                if member.get("virtual") or overrides or signature in inherited_virtual:
                    continue  # the protocol of a subclass
                if member.get("explicitlyDeleted"):
                    deleted.append(member)
                    continue
                self.member(operations, member, scope, "method", member_name, member_name, name)
            elif member_kind == "VarDecl" and member.get("storageClass") == "static":
                written = split_type(member.get("type", {}).get("qualType", ""))[0]
                if kind == "value" and written in (name, qualified):
                    constants.append({"name": member_name, "doc": comment_text(member), "cpp": {"name": member_name}})
                # Any other static datum is not exported.
            elif member_kind == "FieldDecl" and kind == "object":
                self.problem(member, "%s::%s" % (qualified, member_name), "a public field of an object: give it a getter and a setter")
            # Fields of a value class, nested types, aliases, templates, friends and conversions
            # are not operations: the general rules of the README.

        return {
            "name": name,
            "cName": self.type_prefix + name,
            "cpp": qualified,
            "kind": kind,
            "base": base,
            "header": self.ast.header(record),
            "doc": comment_text(record),
            "_qualified": qualified,
            "_operations": operations,
            "_constants": constants,
            "_deleted": deleted,
        }

    def member(self, operations, node, scope, role, name, cpp_name, class_name):
        signature, member = written_signature(node), written_member(node)
        entry = self.excluded_by_rules(class_name, cpp_name, signature, member)
        if entry:
            self.excluded.append({"member": "%s::%s%s" % ("::".join(scope), cpp_name, member), "reason": entry["reason"]})
            return
        try:
            operations.append(self.operation(node, scope, role, name, class_name))
        except Unsupported as error:
            self.problem(node, "%s::%s%s" % ("::".join(scope), cpp_name, member), str(error))

    # ---------------------------------------------------------------- names and properties

    def name_operations(self, operations, stem):
        """The symbol of each operation. Of the overloads of a name the first declared keeps the
        plain symbol — one added after it changes none — and the others say their parameters."""
        seen = {}
        for operation in operations:
            cpp = operation["cpp"]["name"]
            word = snake(cpp.replace("::", "_"))
            base = "%s_create" % stem if operation["role"] == "constructor" else "%s_%s" % (stem, word) if stem else word
            if cpp in seen:
                words = [snake(p["name"]) for p in operation["parameters"]] or ["plain"]
                joiner = "_with_" if operation["role"] == "constructor" else "_"
                base = base + joiner + "_".join(words)
            seen[cpp] = True
            operation["cName"] = "%s_%s" % (self.prefix, base)

    def properties(self, described):
        """Pairs the getters with the setters of a class: `setRotation(float)` and `getRotation()`
        are the property `rotation`. What is left stays a method."""
        operations = described["_operations"]
        methods = [o for o in operations if o["role"] == "method" and not o["static"]]
        by_name = {}
        for operation in methods:
            by_name.setdefault(operation["cpp"]["name"], []).append(operation)

        def getter_for(base):
            for prefix in ("get", "is", ""):
                candidates = by_name.get(prefix + base if prefix else lower_first(base), [])
                for candidate in candidates:
                    if candidate["const"] and not candidate["parameters"] and candidate["returns"]["kind"] != "void":
                        return candidate, prefix
            return None, None

        def same(left, right):
            return {k: v for k, v in left.items() if k != "cpp"} == {k: v for k, v in right.items() if k != "cpp"}

        properties, used = [], set()
        for operation in methods:
            name = operation["cpp"]["name"]
            if not (name.startswith("set") and len(name) > 3 and name[3].isupper()):
                continue
            if len(by_name[name]) != 1 or len(operation["parameters"]) != 1 or operation["returns"]["kind"] != "void":
                continue
            if operation["parameters"][0]["type"]["kind"] == "callback":
                continue
            getter, _ = getter_for(name[3:])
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
            if id(operation) in used or not operation["const"] or operation["parameters"] or operation["returns"]["kind"] == "void":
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
        order = {id(o): index for index, o in enumerate(operations)}
        properties.sort(key=lambda p: order[id(p["getter"])] if p["setter"] is None else min(order[id(p["getter"])], order[id(p["setter"])]))
        return properties, [o for o in operations if id(o) not in used]

    # ---------------------------------------------------------------- the whole

    def finish(self, operation, owner):
        operation["c"] = self.lower(operation, owner)
        result = {key: value for key, value in operation.items() if not key.startswith("_") and key != "role"}
        return result

    def run(self):
        rules = self.rules
        classes = []
        for kind, names in (("value", self.values), ("object", self.objects)):
            for qualified in names:
                described = self.describe_class(qualified, kind)
                if described:
                    classes.append(described)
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

        def ancestors(described):
            chain = []
            while described["base"] and described["base"] in by_name:
                described = by_name[described["base"]]
                chain.append(described)
            return chain

        # A method a class deletes is not available on it, though its base class has it.
        for described in ordered:
            for node in described["_deleted"]:
                signature = (node.get("name"), written_signature(node))
                for ancestor in ancestors(described):
                    for operation in ancestor["_operations"]:
                        if (operation["cpp"]["name"], operation["cpp"]["signature"]) == signature:
                            operation.setdefault("unavailableIn", []).append(described["name"])

        functions = []
        for name in rules.get("functions", []):
            qualified = self.qualify(name)
            nodes = [n for n in self.ast.functions.get(qualified, []) if not n.get("explicitlyDeleted")]
            if not nodes:
                self.problems.append("%s: the function is named in the rules and is not declared in the headers" % qualified)
            for node in nodes:
                try:
                    function = self.operation(node, qualified.split("::")[:-1], "function", name.split("::")[-1], None)
                    function["cpp"]["name"] = name
                    functions.append(function)
                except Unsupported as error:
                    self.problem(node, "%s%s" % (qualified, written_signature(node)), str(error))
        self.name_operations(functions, "")

        out_classes = []
        for described in ordered:
            stem = snake(described["name"])
            self.name_operations(described["_operations"], stem)
            properties, rest = self.properties(described)
            entry = {key: value for key, value in described.items() if not key.startswith("_")}
            entry["cPrefix"] = "%s_%s" % (self.prefix, stem)
            if described["kind"] == "value":
                entry["lifetime"] = {
                    "copy": "%s_%s_copy" % (self.prefix, stem),
                    "release": "%s_%s_release" % (self.prefix, stem),
                }
            elif not described["base"]:
                entry["lifetime"] = {
                    "retain": "%s_%s_retain" % (self.prefix, stem),
                    "release": "%s_%s_release" % (self.prefix, stem),
                    "className": "%s_%s_class_name" % (self.prefix, stem),
                    "identity": "%s_%s_identity" % (self.prefix, stem),
                }
            entry["constructors"] = [self.finish(o, entry) for o in rest if o["role"] == "constructor"]
            entry["constants"] = [
                dict(constant, cName="%s_%s_%s" % (self.prefix, stem, snake(constant["name"])))
                for constant in described["_constants"]
            ]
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
            out_classes.append(entry)

        for entry in self.exclusions:
            if not entry["used"]:
                self.problems.append("rules: the exclusion of '%s' leaves nothing out: no such member is declared" % entry["member"])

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
            "structs": list(self.structs.values()),
            "callbacks": list(self.callbacks.values()),
            "classes": out_classes,
            "functions": [self.finish(f, None) for f in functions],
            "excluded": self.excluded,
        }
        self.check_symbols(described)
        described["abi"]["signature"] = signature_of(described)
        return described

    def runtime(self):
        """What every library has whatever its API — the conventions the version of the ABI
        counts: the string a call returns, the error of a thread, the versions."""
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
                "stringRelease": {
                    "cName": self.prefix + "_string_release",
                    "c": {"returns": "void", "parameters": [{"type": string, "name": "string"}]},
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
        for constant in described_class["constants"]:
            yield constant["cName"], "%s * %s(void)" % (c_name, constant["cName"])
        for operation in described_class["constructors"] + described_class["methods"]:
            yield operation["cName"], line(operation["cName"], operation["c"])
        for found in described_class["properties"]:
            for accessor in (found["getter"], found["setter"]):
                if accessor:
                    yield accessor["cName"], line(accessor["cName"], accessor["c"])
    for function in described["functions"]:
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
    for struct in described["structs"]:
        fields = ";".join("%s %s" % (json.dumps(field["type"], sort_keys=True), field["name"]) for field in struct["fields"])
        lines.append("struct %s{%s}" % (struct["cName"], fields))
    for callback in described["callbacks"]:
        parameters = ",".join("%s %s" % (p["type"], p["name"]) for p in callback["c"]["parameters"])
        lines.append("callback %s:%s(%s)" % (callback["cName"], callback["lifetime"], parameters))
    lines.extend(sorted(text for _, text in symbols_of(described)))
    return hashlib.sha256("\n".join(lines).encode("utf-8")).hexdigest()


def read_ast(arguments, rules):
    """The declarations of the namespace, as Clang prints them for the headers of the rules."""
    source = "".join('#include "%s"\n' % header for header in rules["headers"])
    command = [arguments.clang, "-x", "c++", "-std=" + arguments.std, "-fsyntax-only", "-fparse-all-comments"]
    command += ["-Xclang", "-ast-dump=json", "-Xclang", "-ast-dump-filter=" + rules["namespace"]]
    for directory in arguments.include:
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


def main():
    parser = argparse.ArgumentParser(description="Writes the description of the API of a library from its headers.")
    parser.add_argument("--rules", required=True, help="what is exported and what is left out (rules.json)")
    parser.add_argument("--output", required=True, help="the description to write (.api.json)")
    parser.add_argument("-I", "--include", action="append", default=[], help="an include directory of the library")
    parser.add_argument("-D", "--define", action="append", default=[], help="a definition the library is compiled with")
    parser.add_argument("--clang", default="clang++", help="the Clang that reads the headers")
    parser.add_argument("--std", default="c++20", help="the C++ standard of the library")
    parser.add_argument("--clang-argument", action="append", default=[], help="one more argument for Clang")
    arguments = parser.parse_args()

    with open(arguments.rules, encoding="utf-8") as file:
        rules = json.load(file)
    ast = Ast(read_ast(arguments, rules), rules["namespace"], arguments.include)
    extractor = Extractor(ast, rules)
    described = extractor.run()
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
