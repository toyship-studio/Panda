#pragma once

#include "Bamboo/Base.hpp"

namespace Bamboo {

namespace MaterialAPI {
    void setFloat(MaterialHandle handle, const char *name, float value);
    void setColor(MaterialHandle handle, const char *name, Color color);
    void setTexture(MaterialHandle handle, const char *name, TextureHandle texture);
    // The value of a float field as the material draws it — its own, or the one it takes from its
    // parent; `fallback` when it has no float field of that name.
    float getFloat(MaterialHandle handle, const char *name, float fallback = 0.f);
}; // namespace MaterialAPI

} // namespace Bamboo