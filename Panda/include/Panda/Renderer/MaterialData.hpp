#pragma once

#include "Panda/Serialization/AssetsDtos.hpp"

#include <string>
#include <utility>
#include <vector>

namespace Panda {

struct MaterialField {
    std::string name;
    MaterialFieldType type;
    MaterialFieldValue value;
    // The slot is fed by a system every frame (system maps, impostor atlases, frame
    // parameters): the value lives only in memory — it is not written to .mat and is not
    // shown in the inspector. Orthogonal to the type: a RUNTIME texture stays TEXTURE, a
    // vector — VEC4.
    bool runtime = false;

    MaterialField() = default;

    MaterialField(std::string name, MaterialFieldType type, MaterialFieldValue value, bool runtime = false)
        : name(std::move(name))
        , type(type)
        , value(std::move(value))
        , runtime(runtime) {}

    operator bool() const {
        return !name.empty();
    }
};

struct MaterialData {
    std::vector<MaterialField> inputs;

    void addField(const MaterialField &field);
    MaterialField &getField(const std::string &name);
    std::vector<MaterialField>::iterator findField(const std::string &name);
    bool hasField(const std::string &name) const;
    // Makes the fields those of `reference`, in its order: a field of the same name and value
    // shape keeps its value (VEC4 and COLOR are one shape — a change of interpretation does not
    // reset a color), a missing one comes with the value of the reference, one the reference
    // lacks goes. MATERIAL_FIELDS is packed in the order of the fields, so this is what keeps a
    // material in step with the block its shader declares: the reference is the reflection of a
    // project shader or the template of a built-in one.
    void conformTo(const MaterialData &reference);
};

} // namespace Panda