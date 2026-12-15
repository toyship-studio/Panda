#include "Panda/Serialization/AssetsMapper.hpp"
#include "Panda/GameLogic/GameContext.hpp"
#include "Panda/Base/Base.hpp"

namespace Panda {

void AssetsMapper::toData(MaterialData &data, const MaterialDataDto &dto) {
    data.inputs.clear();
    for (auto &fieldDto : dto.inputs) {
        MaterialField field;
        field.name = fieldDto.name;
        field.type = fieldDto.type;
        field.value = fieldDto.value;
        field.inherited = fieldDto.inherited;
        data.inputs.emplace_back(field);
    }
}

void AssetsMapper::toDto(const MaterialData &data, MaterialDataDto &dto) {
    dto.inputs.clear();
    for (auto &field : data.inputs) {
        if (field.runtime) { continue; } // fed by the system every frame — it has no place in .mat
        MaterialFieldDto fieldDto;
        fieldDto.name = field.name;
        fieldDto.type = field.type;
        fieldDto.value = field.value;
        fieldDto.inherited = field.inherited;
        dto.inputs.emplace_back(fieldDto);
    }
}

void AssetsMapper::toFileDto(const MaterialData &data, bool hasParent, MaterialDataDto &dto) {
    toDto(data, dto);
    if (hasParent) { std::erase_if(dto.inputs, [](const MaterialFieldDto &field) { return field.inherited; }); }
    for (MaterialFieldDto &field : dto.inputs) { field.inherited = false; }
}

} // namespace Panda