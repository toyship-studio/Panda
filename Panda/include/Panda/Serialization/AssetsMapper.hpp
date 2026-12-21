#pragma once

#include "Panda/Serialization/AssetsDtos.hpp"
#include "Panda/Renderer/MaterialData.hpp"

namespace Panda {

class AssetsMapper final {
public:
    static void toData(MaterialData &data, const MaterialDataDto &dto);
    // A cooked material keeps the full shader layout, including empty slots for runtime values.
    // The game has no reflection to rebuild the layout from.
    static void toDto(const MaterialData &data, MaterialDataDto &dto);
    // A .mat holds the authored fields only. With a parent, absence means inheritance.
    static void toFileDto(const MaterialData &data, bool hasParent, MaterialDataDto &dto);
};

} // namespace Panda
