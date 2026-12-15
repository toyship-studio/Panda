#pragma once

#include "Panda/Serialization/AssetsDtos.hpp"
#include "Panda/Renderer/MaterialData.hpp"

namespace Panda {

class AssetsMapper final {
public:
    static void toData(MaterialData &data, const MaterialDataDto &dto);
    // Every field but the runtime ones, each saying whether it is inherited: the cooked material
    // of a game, which has no shader to learn the fields from.
    static void toDto(const MaterialData &data, MaterialDataDto &dto);
    // The fields as a .mat holds them: with a parent, the values the material has of its own; without
    // one, every field. The file does not say inherited — a field it does not hold is one it takes.
    static void toFileDto(const MaterialData &data, bool hasParent, MaterialDataDto &dto);
};

} // namespace Panda
