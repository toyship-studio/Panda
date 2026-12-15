#include "Bamboo/Components/SkyComponentAPI.hpp"
#include "Bamboo/Internal/MainThread.hpp"
#include "Panda/OuterScriptHook.hpp"

namespace Bamboo {

namespace SkyComponentAPI {
    void setAmbientColor(EntityHandle entity, Color color) {
        if (!Internal::requireMainThreadApi("SkyComponentAPI::setAmbientColor")) { return; }
        Panda::ExternalCalls::skyComponent_SetAmbientColor(entity.id, color.r, color.g, color.b, color.a);
    }

    void setAmbientIntensity(EntityHandle entity, float intensity) {
        if (!Internal::requireMainThreadApi("SkyComponentAPI::setAmbientIntensity")) { return; }
        Panda::ExternalCalls::skyComponent_SetAmbientIntensity(entity.id, intensity);
    }

    void setMain(EntityHandle entity) {
        if (!Internal::requireMainThreadApi("SkyComponentAPI::setMain")) { return; }
        Panda::ExternalCalls::entity_SetMain(entity.id, "skyComponent");
    }
} // namespace SkyComponentAPI

} // namespace Bamboo
