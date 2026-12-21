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

namespace {

    MaterialFieldDto &appendField(MaterialDataDto &dto, const MaterialField &field) {
        MaterialFieldDto &fieldDto = dto.inputs.emplace_back();
        fieldDto.name = field.name;
        fieldDto.type = field.type;
        // A template may still carry the last frame's textures or parameters. The game
        // needs the slot in the block or texture list, with a fresh value of its type.
        fieldDto.value = field.runtime
                             ? std::visit([]<typename T>(const T &) -> MaterialFieldValue { return T{}; }, field.value)
                             : field.value;
        return fieldDto;
    }

} // namespace

void AssetsMapper::toDto(const MaterialData &data, MaterialDataDto &dto) {
    dto.inputs.clear();
    for (const MaterialField &field : data.inputs) {
        appendField(dto, field).inherited = field.inherited && !field.runtime;
    }
}

void AssetsMapper::toFileDto(const MaterialData &data, bool hasParent, MaterialDataDto &dto) {
    dto.inputs.clear();
    for (const MaterialField &field : data.inputs) {
        if (field.runtime || (hasParent && field.inherited)) { continue; }
        appendField(dto, field);
    }
}

} // namespace Panda
