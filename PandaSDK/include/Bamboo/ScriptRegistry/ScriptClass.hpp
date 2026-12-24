#pragma once

#include "Bamboo/Allocator.hpp"
#include "Bamboo/Script.hpp"
#include "Bamboo/ScriptRegistry/FieldUtils.hpp"
#include "Panda/ScriptEngine/ABI/ScriptManifest.hpp"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace Bamboo {

// Makes the instance of a class for an entity. Empty result — no instance was made.
using InstantiateScriptFunction = std::function<Bamboo::Shared<Bamboo::Script>(Bamboo::EntityHandle entity)>;
using ScriptFieldType = Panda::ScriptFieldType;
using FieldHandle = Panda::FieldHandle;
using Handle = Panda::Handle;
using ScriptID = Panda::Handle;

// Writes the values the engine holds for a field into the field of an instance: `values` is an
// array of `count` 4-byte items (Panda::Scripting::SetFieldValueFn).
using AssignScriptFieldFunction = void (*)(void *field, const void *values, uint32_t count);

struct ScriptFieldInfo final {
    constexpr ScriptFieldInfo(
        ScriptFieldType type, bool list, const char *name, uint32_t offset, AssignScriptFieldFunction assign,
        const char *kind = nullptr
    )
        : type(type)
        , list(list)
        , kind(kind)
        , name(name)
        , offset(offset)
        , assign(assign) {}

    ScriptFieldType type; // what one value is
    bool list;            // the field is a std::vector of them
    const char *kind;     // of an ASSET field: the kind of its assets (the handle's ASSET_KIND); null otherwise
    const char *name;
    uint32_t offset;
    AssignScriptFieldFunction assign; // null for a type that is not a field type (UNKNOWN)
};

struct ScriptFieldDefinition final {
    constexpr ScriptFieldDefinition(FieldHandle handle, ScriptFieldInfo info)
        : handle(handle)
        , info(info) {}

    FieldHandle handle;
    ScriptFieldInfo info;
};

// Writes the values the engine holds for a field into an instance of a class whose fields are not
// members at an offset — a class written in another language: `field` is the index of the field
// in `fields` of the class, `values` an array of `count` 4-byte items.
using AssignScriptClassFieldFunction =
    std::function<void(Bamboo::Script &script, uint32_t field, const void *values, uint32_t count)>;

struct ScriptClass final {
    const char *name;
    int order = 0;
    InstantiateScriptFunction instantiateFunc;
    std::vector<ScriptFieldDefinition> fields;
    // Of a class of another language (PandaSDK/bindings): it writes its fields itself, so theirs
    // have no offset and no `assign`. Empty for a C++ class.
    AssignScriptClassFieldFunction assignField;
};

} // namespace Bamboo
