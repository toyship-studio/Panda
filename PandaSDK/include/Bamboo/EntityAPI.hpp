#pragma once

#include "Bamboo/Base.hpp"
#include "Bamboo/Allocator.hpp"
#include "ScriptRegistry/ScriptRegistry.hpp"

#include <type_traits>
#include <string>

namespace Bamboo {

class Script;

// The core components a script adds by this enumeration; the components of the modules (the
// bodies and colliders of the Physics module, the terrains) — by their registry name, the key of
// the component in .world ("rigidbody2dComponent", "boxCollider3dComponent", "terrainComponent").
enum class ComponentType {
    MESH_COMPONENT,
    SPRITE_RENDERER_COMPONENT,
    TRANSFORM_COMPONENT,
    DIRECTIONAL_LIGHT_COMPONENT
};

namespace EntityAPI {
    // The script of a class on an entity, and nothing when the entity has none:
    //
    //     if (auto coin = EntityAPI::getScript<Coin>(sensor)) { coin->take(); }
    //
    // `T` is the class of the script or anything it is derived from — a base class, an interface
    // several scripts have. Of several scripts that fit, any one is returned. The script ends
    // with its entity: ask again rather than keep what was returned.
    template<typename T>
        requires std::is_class_v<T>
    Shared<T> getScript(EntityHandle handle) {
        for (const auto &[id, entry] : getScriptRegistry()->getEntityScripts(handle).instances) {
            if (Shared<T> script = SharedCast<T>(entry.script)) { return script; }
        }
        return {};
    }

    void addComponent(EntityHandle handle, ComponentType type);
    // A component by its registry name (an unknown name is reported by the engine and ignored).
    void addComponent(EntityHandle handle, const char *componentName);
    bool hasComponent(EntityHandle handle, const char *componentName);
    // Removes the component by its registry name; the systems follow (a removed joint component
    // destroys the joint, a removed collider leaves the body). Nothing happens without the component.
    void removeComponent(EntityHandle handle, const char *componentName);

    const char *getName(EntityHandle handle);
}; // namespace EntityAPI

} // namespace Bamboo
