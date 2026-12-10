#include "Panda/Renderer/MaterialData.hpp"

#include <algorithm>

namespace Panda {

void MaterialData::addField(const MaterialField &field) {
    inputs.emplace_back(field);
}

std::vector<MaterialField>::iterator MaterialData::findField(const std::string &name) {
    return std::find_if(inputs.begin(), inputs.end(), [&](const MaterialField &item) { return item.name == name; });
}

MaterialField &MaterialData::getField(const std::string &name) {
    return *findField(name);
}

bool MaterialData::hasField(const std::string &name) const {
    return std::any_of(inputs.begin(), inputs.end(), [&](const MaterialField &item) { return item.name == name; });
}

void MaterialData::conformTo(const MaterialData &reference) {
    const auto isVector = [](MaterialFieldType type) {
        return type == MaterialFieldType::VEC4 || type == MaterialFieldType::COLOR;
    };
    std::vector<MaterialField> fields;
    fields.reserve(reference.inputs.size());
    for (const MaterialField &referenceField : reference.inputs) {
        MaterialField field = referenceField;
        const auto own = findField(referenceField.name);
        if (own != inputs.end() && (own->type == field.type || (isVector(own->type) && isVector(field.type)))) {
            field.value = own->value;
        }
        fields.push_back(std::move(field));
    }
    inputs = std::move(fields);
}

} // namespace Panda