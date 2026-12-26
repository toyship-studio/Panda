#include "Panda/ScriptEngine/InnerScriptHook.hpp"
#include "Panda/UI/GameUI.hpp"
#include "Panda/Application/Application.hpp"
#include "Panda/GameLogic/Input.hpp"
#include "Panda/GameLogic/GameContext.hpp"
#include "Rain/TypeName.hpp"
#include "Panda/GameLogic/World.hpp"
#include "Panda/Assets/FontAsset.hpp"
#include "Panda/Assets/StaticResources.hpp"
#include "Panda/Extensions/Extensions.hpp"
#include "Panda/Assets/WorldAsset.hpp"

#include <Fern/Fern.hpp>
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include <unordered_set>

namespace Panda {

std::unordered_map<UUID, AssetRef<Asset>> s_scriptCreatedAssets;

namespace {

    // The mistakes said in this run of the game (logScriptMistake).
    std::unordered_set<std::string> s_scriptMistakes;

} // namespace

void logScriptMistake(const char *format, ...) {
    char message[512];
    va_list arguments;
    va_start(arguments, format);
    std::vsnprintf(message, sizeof(message), format, arguments);
    va_end(arguments);
    if (s_scriptMistakes.insert(message).second) { LOG_ERROR_EDITOR("%s", message); }
}

void forgetScriptMistakes() {
    s_scriptMistakes.clear();
}

// The entity is looked up in the running world: scripts exist and act only there.
Entity resolveScriptEntity(Handle entityHandle) {
    World *world = GameContext::getRunningWorld();
    Entity entity = world ? world->getById(entityHandle) : Entity();
    if (!entity.isValid()) {
        logScriptMistake("A script refers to entity %u, which does not exist.", static_cast<uint32_t>(entityHandle));
    }
    return entity;
}

Entity resolveScriptEntity(Handle entityHandle, entt::id_type component) {
    Entity entity = resolveScriptEntity(entityHandle);
    if (!entity.isValid() || entity.hasComponent(component)) { return entity; }
    const ComponentType *type = GameContext::getExtensions().components.find(component);
    logScriptMistake(
        "A script uses the %s of the entity %s, which has none.",
        type != nullptr ? type->name.c_str() : "component",
        entity.getName().c_str()
    );
    return Entity();
}

namespace {

    // The component a call is about; nullptr — see resolveScriptEntity.
    template<typename Component>
    Component *scriptComponent(Handle entityHandle) {
        Entity entity = resolveScriptEntity(entityHandle, entt::type_hash<Component>::value());
        return entity.isValid() ? &entity.getComponent<Component>() : nullptr;
    }

    // The same for a material: a field of the script left empty, a file that is gone.
    MaterialAsset *scriptMaterial(Handle materialHandle) {
        MaterialAsset *material = AssetRef<MaterialAsset>(materialHandle).get();
        if (material == nullptr) {
            logScriptMistake(
                "A script refers to material %u, which does not exist.", static_cast<uint32_t>(materialHandle)
            );
        }
        return material;
    }

} // namespace

namespace InternalCalls {

    /// APPLICATION

    void application_Quit() {
        GameContext::requestQuit(); // the editor intercepts it (Stop), the runtime closes the application
    }

    // The size of the view of the game, in the points the pointer is given in: the Game tab in
    // the editor, the window in a game.
    uint32_t application_GetWidth() {
        const Rect frame = Input::getViewportFrame();
        if (frame.size.width > 0.f) { return static_cast<uint32_t>(frame.size.width); }
        return Panda::Application::get()->getMainWindow()->getSize().width;
    }

    uint32_t application_GetHeight() {
        const Rect frame = Input::getViewportFrame();
        if (frame.size.height > 0.f) { return static_cast<uint32_t>(frame.size.height); }
        return Panda::Application::get()->getMainWindow()->getSize().height;
    }

    float application_GetTime() {
        return Panda::Application::get()->getTime();
    }

    bool application_IsCursorLocked() {
        return Input::isCursorVirtual() ? Input::isVirtualCursorLocked() : Fern::isCursorLocked();
    }

    void application_SetCursorLocked(bool locked) {
        if (locked && !Input::isFocused()) { return; } // the game has no input focus: lock it again in onApplicationFocus(true)
        // A driven game (Input::setCursorVirtual) leaves the real cursor to the user.
        if (Input::isCursorVirtual()) {
            Input::setVirtualCursorLocked(locked);
            return;
        }
        Fern::setCursorLocked(locked);
    }

    uint32_t application_GetPersistentDataPath(void *destination, uint32_t destinationSize) {
        // The folder appears when a game asks where it is: a game that keeps nothing leaves
        // nothing on the disk of the player.
        const path_t &directory = GameContext::getPersistentDataPath();
        if (!directory.empty()) {
            std::error_code error;
            std::filesystem::create_directories(directory, error);
        }
        const std::string path = directory.string();
        const uint32_t length = static_cast<uint32_t>(path.size());
        if (destination != nullptr && destinationSize >= length + 1) {
            std::memcpy(destination, path.c_str(), length + 1);
        }
        return length;
    }

    void haptics_Play(uint32_t haptic) {
        // The platform decides: a phone plays it on its motor, a desktop has none in the hand.
        Fern::playHaptic(static_cast<Fern::Haptic>(std::min<uint32_t>(haptic, 2)));
    }

    /// INPUT

    bool input_IsKeyPressed(int key) {
        return Input::isKeyPressed((Fern::Key)key);
    }

    bool input_IsKeyJustPressed(int key) {
        return Input::isKeyJustPressed((Fern::Key)key);
    }

    bool input_IsMouseButtonPressed(int key) {
        return Input::isMouseButtonPressed((Fern::MouseButton)key);
    }

    bool input_IsMouseButtonJustPressed(int key) {
        return Input::isMouseButtonJustPressed((Fern::MouseButton)key);
    }

    double input_GetMouseDeltaX() {
        return Input::getMouseDeltaX();
    }

    double input_GetMouseDeltaY() {
        return Input::getMouseDeltaY();
    }

    int input_GetTouchCount() {
        return Input::touchCount();
    }

    void input_GetMousePosition(float *x, float *y) {
        if (x) { *x = static_cast<float>(Input::getMouseViewportPositionX()); }
        if (y) { *y = static_cast<float>(Input::getMouseViewportPositionY()); }
    }

    void input_GetMouseScroll(float *x, float *y) {
        if (x) { *x = static_cast<float>(Input::getMouseScrollX()); }
        if (y) { *y = static_cast<float>(Input::getMouseScrollY()); }
    }

    bool input_GetTouch(int index, int *id, float *x, float *y) {
        if (index < 0 || index >= Input::touchCount()) { return false; }

        // In the view of the game, as the mouse: the Game tab in the editor, the window in a game.
        Input::Touch touch = Input::getTouch(index);
        const Rect frame = Input::getViewportFrame();
        if (id) { *id = touch.id; }
        if (x) { *x = touch.x - frame.origin.x; }
        if (y) { *y = touch.y - frame.origin.y; }
        return true;
    }

    /// WORLD

    void world_Load(Handle worldHandle) {
        GameContext::requestWorldLoad(AssetId(worldHandle));
    }

    // The world functions act in the running world. A call that arrives while no world runs (a
    // UI callback of the bundle after the stop) finds nothing and creates nothing.
    Handle world_FindByTag(const char *tag) {
        World *world = GameContext::getRunningWorld();
        if (!world) { return 0; }
        Entity entity = world->findByTag(tag);
        return entity.isValid() ? (Handle)entity.getId() : 0; // not found — 0, not a getId assert
    }

    uint32_t world_FindAllByTag(const char *tag, Handle *entityHandles, uint32_t capacity) {
        World *world = GameContext::getRunningWorld();
        if (!world) { return 0; }
        std::vector<Entity> entities = world->findAllByTag(tag);
        const uint32_t count = static_cast<uint32_t>(entities.size());
        if (!entityHandles || capacity == 0) { return count; }

        const uint32_t writeCount = std::min(count, capacity);
        for (uint32_t i = 0; i < writeCount; ++i) {
            entityHandles[i] = entities[i].getId();
        }
        return count;
    }

    Handle world_CreateEntity(const char *tag) {
        World *world = GameContext::getRunningWorld();
        if (!world) { return 0; }
        Entity entity = world->instantiateEntity();
        entity.setName(tag);
        return entity.getId();
    }

    Handle world_Instantiate(Handle original, Handle parentHandle, const float *position, const float *rotation) {
        World *world = GameContext::getRunningWorld();
        if (!world || !original) { return 0; }
        EntityPlacement placement;
        // A parent that does not exist is an error of the script (said once), not a root.
        if (parentHandle) {
            placement.parent = resolveScriptEntity(parentHandle);
            if (!placement.parent.isValid()) { return 0; }
        }
        if (position) { placement.position = glm::vec3(position[0], position[1], position[2]); }
        if (rotation) { placement.rotation = glm::quat(rotation[0], rotation[1], rotation[2], rotation[3]); }
        // An entity of the world first: the ids of a world are its own, and an entity never gets
        // the id of an asset (World::newEntityId).
        Entity source = world->getById(original);
        Entity created;
        if (source.isValid()) {
            created = world->duplicateEntity(source, placement);
        } else if (AssetHandler *assets = GameContext::getAssetHandler(); assets != nullptr && assets->hasAsset(original)) {
            created = world->instantiate(AssetRef<WorldAsset>(AssetId(original)), UUID(0), placement);
        }
        if (!created.isValid()) {
            logScriptMistake(
                "A script asks for a copy of %u, which is neither an entity of the world nor a world.",
                static_cast<uint32_t>(original)
            );
            return 0;
        }
        return created.getId();
    }

    void world_DestroyEntity(Handle id) {
        Entity entity = resolveScriptEntity(id);
        if (!entity.isValid()) { return; }
        entity.getWorld()->destroy(entity); // a running world: after the callbacks
    }

    // The sky of an entity (SkyComponent): what a script changes of it — a day that turns to
    // night. A world shows its main sky; a spare one changes and shows nothing until it is made
    // the main one (entity_SetMain).
    SkyComponent *scriptSky(Handle id) {
        Entity entity = resolveScriptEntity(id, entt::type_hash<SkyComponent>::value());
        if (!entity.isValid()) { return nullptr; }
        entity.setWorldChanged();
        return &entity.getComponent<SkyComponent>();
    }

    void skyComponent_SetAmbientColor(Handle id, float r, float g, float b, float a) {
        if (SkyComponent *sky = scriptSky(id)) { sky->ambientColor = Color(r, g, b, a); }
    }

    void skyComponent_SetAmbientIntensity(Handle id, float intensity) {
        if (SkyComponent *sky = scriptSky(id)) { sky->ambientIntensity = intensity; }
    }

    // The component of the entity becomes the main one of its kind (the camera, the sun, the sky,
    // the wind — a component type that has the main one: ComponentType::isMain).
    void entity_SetMain(Handle id, const char *component) {
        if (component == nullptr) { return; }
        const ComponentType *type = GameContext::getExtensions().components.find(component);
        if (type == nullptr || type->setMain == nullptr) {
            logScriptMistake("setMain: %s is not a kind a world has one main of.", component);
            return;
        }
        Entity entity = resolveScriptEntity(id, type->typeId);
        if (entity.isValid()) { entity.getWorld()->setMain(*type, entity); }
    }

    /// ENTITY

    // Components by name — the component type registry (Extensions::components): the key of the
    // type in .world; the modules' types work the same way as the core's.
    // A component type by its registry name from a script; an unknown name — a module that is not
    // in the game, a typo — is a mistake of the script, and the call a no-op.
    const ComponentType *componentTypeNamed(const char *type) {
        if (type == nullptr) { return nullptr; }
        const ComponentType *componentType = GameContext::getExtensions().components.find(type);
        if (componentType == nullptr) {
            logScriptMistake("A script asks for a component the game does not have: %s.", type);
        }
        return componentType;
    }

    void entity_CreateComponent(Handle entityHandle, const char *type) {
        Entity entity = resolveScriptEntity(entityHandle);
        if (!entity.isValid()) { return; }
        const ComponentType *componentType = componentTypeNamed(type);
        if (componentType == nullptr || componentType->create == nullptr) { return; }
        if (entity.hasComponent(componentType->typeId)) { return; }
        componentType->create(entity);
    }

    bool entity_HasComponent(Handle entityHandle, const char *type) {
        Entity entity = resolveScriptEntity(entityHandle);
        if (!entity.isValid()) { return false; }
        const ComponentType *componentType = componentTypeNamed(type);
        return componentType != nullptr && entity.hasComponent(componentType->typeId);
    }

    void entity_RemoveComponent(Handle entityHandle, const char *type) {
        Entity entity = resolveScriptEntity(entityHandle);
        if (!entity.isValid()) { return; }
        const ComponentType *componentType = componentTypeNamed(type);
        if (componentType == nullptr || componentType->remove == nullptr) { return; }
        if (entity.hasComponent(componentType->typeId)) { componentType->remove(entity); }
    }

    const char *entity_GetName(Handle entityId) {
        Entity entity = resolveScriptEntity(entityId);
        if (!entity.isValid()) { return ""; }
        return entity.getName().c_str();
    }

    /// TRANSFORM COMPONENT

    void transformComponent_GetPosition(Handle entityHandle, float *x, float *y, float *z) {
        Entity entity = resolveScriptEntity(entityHandle);
        if (!entity.isValid()) {
            *x = 0.f;
            *y = 0.f;
            *z = 0.f;
            return;
        }
        TransformComponent &transformComponent = entity.getTransform();
        glm::vec3 position = transformComponent.getPosition();
        *x = position.x;
        *y = position.y;
        *z = position.z;
    }

    void transformComponent_SetPosition(Handle entityHandle, float x, float y, float z) {
        Entity entity = resolveScriptEntity(entityHandle);
        if (!entity.isValid()) { return; }
        TransformComponent &transformComponent = entity.getTransform();
        transformComponent.setPosition({x, y, z});
        entity.transformUpdated();
    }

    void transformComponent_Translate(Handle entityHandle, float x, float y, float z) {
        Entity entity = resolveScriptEntity(entityHandle);
        if (!entity.isValid()) { return; }
        TransformComponent &transformComponent = entity.getTransform();
        transformComponent.translate({x, y, z});
        entity.transformUpdated();
    }

    void transformComponent_GetRotationEuler(Handle entityHandle, float *x, float *y, float *z) {
        Entity entity = resolveScriptEntity(entityHandle);
        if (!entity.isValid()) {
            *x = 0.f;
            *y = 0.f;
            *z = 0.f;
            return;
        }
        TransformComponent &transformComponent = entity.getTransform();
        glm::vec3 rotation = transformComponent.getRotationEuler();
        *x = rotation.x;
        *y = rotation.y;
        *z = rotation.z;
    }

    void transformComponent_SetRotationEuler(Handle entityHandle, float x, float y, float z) {
        Entity entity = resolveScriptEntity(entityHandle);
        if (!entity.isValid()) { return; }
        TransformComponent &transformComponent = entity.getTransform();
        transformComponent.setRotationEuler({x, y, z});
        entity.transformUpdated();
    }

    void transformComponent_RotateEuler(Handle entityHandle, float x, float y, float z) {
        Entity entity = resolveScriptEntity(entityHandle);
        if (!entity.isValid()) { return; }
        TransformComponent &transformComponent = entity.getTransform();
        transformComponent.rotateEuler({x, y, z});
        entity.transformUpdated();
    }

    void transformComponent_GetRotation(Handle entityHandle, float *w, float *x, float *y, float *z) {
        Entity entity = resolveScriptEntity(entityHandle);
        if (!entity.isValid()) {
            *w = 0.f;
            *x = 0.f;
            *y = 0.f;
            *z = 0.f;
            return;
        }
        TransformComponent &transformComponent = entity.getTransform();
        glm::quat rotation = transformComponent.getRotation();
        *w = rotation.w;
        *x = rotation.x;
        *y = rotation.y;
        *z = rotation.z;
    }

    void transformComponent_SetRotation(Handle entityHandle, float w, float x, float y, float z) {
        Entity entity = resolveScriptEntity(entityHandle);
        if (!entity.isValid()) { return; }
        TransformComponent &transformComponent = entity.getTransform();
        transformComponent.setRotation({w, x, y, z});
        entity.transformUpdated();
    }

    void transformComponent_GetScale(Handle entityHandle, float *x, float *y, float *z) {
        Entity entity = resolveScriptEntity(entityHandle);
        if (!entity.isValid()) {
            *x = 0.f;
            *y = 0.f;
            *z = 0.f;
            return;
        }
        TransformComponent &transformComponent = entity.getTransform();
        glm::vec3 scale = transformComponent.getScale();
        *x = scale.x;
        *y = scale.y;
        *z = scale.z;
    }

    void transformComponent_SetScale(Handle entityHandle, float x, float y, float z) {
        Entity entity = resolveScriptEntity(entityHandle);
        if (!entity.isValid()) { return; }
        TransformComponent &transformComponent = entity.getTransform();
        transformComponent.setScale({x, y, z});
        // The scale changes the shape size — a full rebuild of the collider, not a teleport.
        entity.scaleUpdated();
    }

    /// SPRITE RENDERER COMPONENT

    void spriteRendererComponent_GetColor(Handle entityHandle, float *r, float *g, float *b, float *a) {
        const SpriteRendererComponent *sprite = scriptComponent<SpriteRendererComponent>(entityHandle);
        const Color color = sprite != nullptr ? sprite->color : Color(0.f, 0.f, 0.f, 0.f);
        *r = color.r;
        *g = color.g;
        *b = color.b;
        *a = color.a;
    }

    void spriteRendererComponent_SetColor(Handle entityHandle, float r, float g, float b, float a) {
        if (auto *sprite = scriptComponent<SpriteRendererComponent>(entityHandle)) {
            sprite->color = Color(r, g, b, a);
        }
    }

    void spriteRendererComponent_GetMaterial(Handle entityHandle, Handle *materialId) {
        const SpriteRendererComponent *sprite = scriptComponent<SpriteRendererComponent>(entityHandle);
        *materialId = sprite != nullptr ? Handle(sprite->material.getId()) : 0;
    }

    void spriteRendererComponent_SetMaterial(Handle entityHandle, Handle materialId) {
        if (auto *sprite = scriptComponent<SpriteRendererComponent>(entityHandle)) {
            sprite->material = AssetRef<Asset>(materialId);
        }
    }

    void spriteRendererComponent_GetTexture(Handle entityHandle, Handle *textureId) {
        const SpriteRendererComponent *sprite = scriptComponent<SpriteRendererComponent>(entityHandle);
        *textureId = sprite != nullptr ? Handle(sprite->texture.getId()) : 0;
    }

    void spriteRendererComponent_SetTexture(Handle entityHandle, Handle textureId) { // 0 — no texture
        if (textureId && !AssetRef<TextureAsset>(textureId)) {
            logScriptMistake("A script refers to texture %u, which does not exist.", static_cast<uint32_t>(textureId));
            return;
        }
        if (auto *sprite = scriptComponent<SpriteRendererComponent>(entityHandle)) {
            sprite->texture = AssetRef<Asset>(textureId);
        }
    }

    void spriteRendererComponent_SetCell(Handle entityHandle, int cols, int rows, int index) {
        auto *sprite = scriptComponent<SpriteRendererComponent>(entityHandle);
        if (sprite == nullptr) { return; }
        sprite->cols = cols;
        sprite->rows = rows;
        sprite->index = index;
    }

    /// MESH COMPONENT

    void meshComponent_GetMesh(Handle entityHandle, Handle *meshHandle) {
        const RuntimeMeshComponent *mesh = scriptComponent<RuntimeMeshComponent>(entityHandle);
        *meshHandle = mesh != nullptr ? Handle(mesh->runtimeMesh.getId()) : 0;
    }

    void meshComponent_SetMesh(Handle entityHandle, Handle meshHandle) {
        if (auto *mesh = scriptComponent<RuntimeMeshComponent>(entityHandle)) {
            mesh->runtimeMesh = AssetRef<Asset>(meshHandle);
        }
    }

    void meshComponent_SetMaterial(Handle entityHandle, Handle materialHandle) {
        if (scriptMaterial(materialHandle) == nullptr) { return; }
        if (auto *mesh = scriptComponent<RuntimeMeshComponent>(entityHandle)) {
            mesh->material = AssetRef<Asset>(materialHandle);
        }
    }

    /// DIRECTIONAL LIGHT COMPONENT

    void directionalLightComponent_SetColor(Handle entityHandle, float r, float g, float b, float a) {
        if (auto *light = scriptComponent<DirectionalLightComponent>(entityHandle)) {
            light->color = Color(r, g, b, a);
        }
    }

    void directionalLightComponent_SetIntensity(Handle entityHandle, float intensity) {
        if (auto *light = scriptComponent<DirectionalLightComponent>(entityHandle)) { light->intensity = intensity; }
    }

    void directionalLightComponent_SetEnabled(Handle entityHandle, bool enabled) {
        if (auto *light = scriptComponent<DirectionalLightComponent>(entityHandle)) { light->isEnabled = enabled; }
    }

    /// POINT LIGHT COMPONENT

    // A lamp of a script: the component is made by the first call.
    void pointLightComponent_Set(Handle entityHandle, float r, float g, float b, float intensity, float radius, bool enabled) {
        Entity entity = resolveScriptEntity(entityHandle);
        if (!entity.isValid()) { return; }
        PointLightComponent &light =
            entity.hasComponent<PointLightComponent>() ? entity.getComponent<PointLightComponent>() : entity.addComponent<PointLightComponent>();
        light.color = Color(r, g, b, 1.f);
        light.intensity = intensity;
        light.radius = radius;
        light.isEnabled = enabled;
    }

    /// CAMERA COMPONENT

    void cameraComponent_SetFieldOfView(Handle entityHandle, float degrees) {
        if (auto *camera = scriptComponent<CameraComponent>(entityHandle)) { camera->camera.setFieldOfView(degrees); }
    }

    float cameraComponent_GetFieldOfView(Handle entityHandle) {
        auto *camera = scriptComponent<CameraComponent>(entityHandle);
        return camera != nullptr ? camera->camera.getFieldOfView() : 0.f;
    }

    void cameraComponent_SetPostprocessingEnabled(Handle entityHandle, uint32_t enabled) {
        if (auto *camera = scriptComponent<CameraComponent>(entityHandle)) {
            camera->postprocessingEnabled = enabled != 0;
        }
    }

    void cameraComponent_GetPostprocessingEnabled(Handle entityHandle, uint32_t *enabled) {
        const CameraComponent *camera = scriptComponent<CameraComponent>(entityHandle);
        *enabled = camera != nullptr && camera->postprocessingEnabled ? 1 : 0;
    }

    void cameraComponent_SetBloom(Handle entityHandle, uint32_t enabled, float intensity, float radius) {
        auto *camera = scriptComponent<CameraComponent>(entityHandle);
        if (camera == nullptr) { return; }
        camera->bloomEnabled = enabled != 0;
        camera->bloomIntensity = intensity;
        camera->bloomRadius = radius;
    }

    void cameraComponent_GetBloom(Handle entityHandle, uint32_t *enabled, float *intensity, float *radius) {
        const CameraComponent *camera = scriptComponent<CameraComponent>(entityHandle);
        *enabled = camera != nullptr && camera->bloomEnabled ? 1 : 0;
        *intensity = camera != nullptr ? camera->bloomIntensity : 0.f;
        *radius = camera != nullptr ? camera->bloomRadius : 0.f;
    }

    /// MATERIAL

    // A value for a field of a material. The field has to be there and to hold such values: a color
    // that was given a number would be read as a color by the next draw.
    void setMaterialField(Handle materialHandle, const char *name, MaterialFieldValue value) {
        MaterialAsset *material = scriptMaterial(materialHandle);
        if (material == nullptr || name == nullptr) { return; }
        for (const MaterialField &field : material->getData().inputs) {
            if (field.name != name) { continue; }
            if (field.value.index() == value.index()) {
                material->setFieldValue(name, std::move(value));
            } else {
                logScriptMistake(
                    "A script gives the field %s of material %u a value of another type.",
                    name,
                    static_cast<uint32_t>(materialHandle)
                );
            }
            return;
        }
        logScriptMistake(
            "A script sets the field %s of material %u, which has no such field.",
            name,
            static_cast<uint32_t>(materialHandle)
        );
    }

    void material_SetFloatValue(Handle materialHandle, const char *name, float value) {
        setMaterialField(materialHandle, name, value);
    }

    void material_SetVec4Value(Handle materialHandle, const char *name, float r, float g, float b, float a) {
        setMaterialField(materialHandle, name, Vec4(r, g, b, a));
    }

    void material_SetTextureValue(Handle materialHandle, const char *name, Handle value) {
        setMaterialField(materialHandle, name, AssetRef<Asset>(value));
    }

    float material_GetFloatValue(Handle materialHandle, const char *name, float fallback) {
        const MaterialAsset *material = scriptMaterial(materialHandle);
        return material != nullptr ? material->getFloatFieldValue(name, fallback) : fallback;
    }

    /// TEXTURE

    uint32_t texture_ReadPixelsRGBA8(
        Handle textureHandle, uint32_t *width, uint32_t *height, void *destination, uint32_t destinationSize
    ) {
        if (width) { *width = 0; }
        if (height) { *height = 0; }

        AssetHandler *assetHandler = GameContext::getAssetHandler();
        if (!assetHandler || !textureHandle) { return 0; }

        std::vector<unsigned char> pixels;
        uint32_t textureWidth = 0;
        uint32_t textureHeight = 0;
        if (!assetHandler->readTexturePixelsRGBA8(textureHandle, &textureWidth, &textureHeight, pixels)) { return 0; }
        if (pixels.size() > UINT32_MAX) { return 0; }

        if (width) { *width = textureWidth; }
        if (height) { *height = textureHeight; }
        const uint32_t requiredSize = static_cast<uint32_t>(pixels.size());
        if (destination && destinationSize >= requiredSize) {
            std::memcpy(destination, pixels.data(), requiredSize);
        }
        return requiredSize;
    }

    /// FONT

    uint32_t font_ReadData(Handle fontHandle, void *destination, uint32_t destinationSize) {
        if (!fontHandle || !GameContext::getAssetHandler()) { return 0; }
        AssetRef<FontAsset> ref{AssetId(fontHandle)};
        const FontAsset *font = ref.get();
        if (!font || font->isEmpty() || font->data().size() > UINT32_MAX) { return 0; }
        const uint32_t size = static_cast<uint32_t>(font->data().size());
        if (destination && destinationSize >= size) { std::memcpy(destination, font->data().data(), size); }
        return size;
    }

    /// MESH

    void mesh_Create(Handle *handle) {
        // An id of the runtime range: it cannot fall on an asset of the project.
        auto meshRef = GameContext::getAssetHandler()->createRuntimeAsset<RuntimeMeshAsset>();
        *handle = meshRef.getId();
        s_scriptCreatedAssets[meshRef.getId()] = meshRef.asBaseAsset();
    }

    void mesh_Update(
        Handle handle, const void *vertices, uint32_t verticesCount, const void *indices, uint32_t indicesCount
    ) {
        auto meshRef = AssetRef<RuntimeMeshAsset>(handle);
        if (!meshRef) {
            logScriptMistake("A script refers to mesh %u, which does not exist.", static_cast<uint32_t>(handle));
            return;
        }
        uint32_t verticesSize = sizeof(Vertex) * verticesCount;
        Foundation::Memory vertexBuffer = Foundation::Memory::copying(vertices, verticesSize);
        uint32_t indicesSize = sizeof(uint32_t) * indicesCount;
        Foundation::Memory indexBuffer = Foundation::Memory::copying(indices, indicesSize);
        MeshData meshData(StaticResources::generalVertexLayout, vertexBuffer, verticesSize, indexBuffer, indicesCount);
        meshData.vertexStride = sizeof(Vertex); // the position comes first — AABB for culling
        meshRef->update(meshData);
    }

    // The model is read from its file once for the two calls of the pattern (the counts, then the
    // buffers) and let go after the fill.
    bool mesh_Read(
        Handle meshHandle, void *vertices, uint32_t vertexCapacity, uint32_t *vertexCount, uint32_t *indices,
        uint32_t indexCapacity, uint32_t *indexCount
    ) {
        static Handle s_readHandle = 0;
        static std::vector<Vertex> s_readVertices;
        static std::vector<uint32_t> s_readIndices;
        if (vertexCount) { *vertexCount = 0; }
        if (indexCount) { *indexCount = 0; }
        AssetHandler *assetHandler = GameContext::getAssetHandler();
        if (!assetHandler || !meshHandle) { return false; }
        if (s_readHandle != meshHandle) {
            s_readHandle = 0;
            s_readVertices.clear();
            s_readIndices.clear();
            std::vector<ImportedMeshData> meshes;
            if (!assetHandler->readMeshData(AssetId(meshHandle), meshes)) {
                logScriptMistake(
                    "A script reads mesh %u, which is not a mesh asset of the project.",
                    static_cast<uint32_t>(meshHandle)
                );
                return false;
            }
            for (const ImportedMeshData &mesh : meshes) {
                for (const ImportedPrimitiveData &primitive : mesh.primitives) {
                    const uint32_t base = static_cast<uint32_t>(s_readVertices.size());
                    s_readVertices.insert(s_readVertices.end(), primitive.vertices.begin(), primitive.vertices.end());
                    for (uint32_t index : primitive.indices) { s_readIndices.push_back(base + index); }
                }
            }
            s_readHandle = meshHandle;
        }
        if (vertexCount) { *vertexCount = static_cast<uint32_t>(s_readVertices.size()); }
        if (indexCount) { *indexCount = static_cast<uint32_t>(s_readIndices.size()); }
        if (vertices && indices && vertexCapacity >= s_readVertices.size() && indexCapacity >= s_readIndices.size()) {
            std::memcpy(vertices, s_readVertices.data(), s_readVertices.size() * sizeof(Vertex));
            std::memcpy(indices, s_readIndices.data(), s_readIndices.size() * sizeof(uint32_t));
            s_readHandle = 0;
            s_readVertices = {};
            s_readIndices = {};
        }
        return true;
    }

    void mesh_Delete(Handle handle) {
        if (!s_scriptCreatedAssets.contains(handle)) {
            logScriptMistake(
                "Mesh %u was not created by a script: a script deletes only the meshes it created.",
                static_cast<uint32_t>(handle)
            );
            return;
        }
        s_scriptCreatedAssets.erase(handle);
    }

    /// RUNTIME TEXTURE (a mirror of the runtime meshes: dynamic textures of games)

    void texture_CreateRGBA8(uint32_t width, uint32_t height, Handle *handle) {
        AssetHandler *assetHandler = GameContext::getAssetHandler();
        Miren::TextureCreate create;
        create.m_format = Miren::TextureFormat::RGBA8;
        create.m_width = static_cast<uint16_t>(width);
        create.m_height = static_cast<uint16_t>(height);
        create.m_minFiltering = Miren::LINEAR;
        create.m_magFiltering = Miren::LINEAR;
        create.m_wrap = Miren::CLAMP;
        create.m_numMips = 0;
        const size_t sizeBytes = static_cast<size_t>(width) * height * 4;
        Foundation::Memory pixels = Foundation::Memory::alloc(sizeBytes);
        std::memset(pixels.data, 0, sizeBytes);
        create.m_data = pixels;
        auto textureRef = assetHandler->createRuntimeAsset<TextureAsset>(create);
        *handle = textureRef.getId();
        s_scriptCreatedAssets[textureRef.getId()] = textureRef.asBaseAsset();
    }

    void texture_UpdateRGBA8(Handle handle, const void *pixels, uint32_t sizeBytes) {
        auto textureRef = AssetRef<TextureAsset>(handle);
        if (!textureRef) {
            logScriptMistake("A script refers to texture %u, which does not exist.", static_cast<uint32_t>(handle));
            return;
        }
        const Size textureSize = textureRef->getSize();
        const uint32_t expectedBytes =
            static_cast<uint32_t>(textureSize.width) * static_cast<uint32_t>(textureSize.height) * 4;
        if (sizeBytes != expectedBytes) {
            logScriptMistake(
                "Texture %u: the update has %u bytes, the texture takes %u.",
                static_cast<uint32_t>(handle),
                sizeBytes,
                expectedBytes
            );
            return;
        }
        Miren::updateTexture(textureRef->getMirenHandle(), Foundation::Memory::copying(pixels, sizeBytes));
    }

    void texture_Delete(Handle handle) {
        if (!s_scriptCreatedAssets.contains(handle)) {
            logScriptMistake(
                "Texture %u was not created by a script: a script deletes only the textures it created.",
                static_cast<uint32_t>(handle)
            );
            return;
        }
        s_scriptCreatedAssets.erase(handle);
    }

    /// HOST API TABLES — named tables of contributions, see ScriptHostApis.hpp.

    const void *hostApiTable_Find(const char *name, uint32_t version) {
        const ScriptHostApiRegistry &registry = GameContext::getExtensions().scriptHostApis;
        const std::string_view wanted = name != nullptr ? name : "";
        const void *table = registry.find(wanted, version);
        if (table != nullptr) { return table; }
        // The table is there in another version: the scripts were built with another SDK than the
        // engine has, and every call of that API would do nothing in silence.
        for (const ScriptHostApiTable &other : registry.tables()) {
            if (other.name != wanted) { continue; }
            logScriptMistake(
                "The scripts were built for the \"%s\" API of version %u, the engine has version %u: its calls do "
                "nothing until the scripts are built again.",
                other.name.c_str(),
                version,
                other.version
            );
        }
        return nullptr;
    }

    /// CONSOLE

    // A line a script logs is for the user: in the editor it goes to the Output panel, and the
    // log of the editor writes it to the console as well — one call, or the console has it twice.
    void console_Log(int type, const char *message) {
        const char *safeMessage = message ? message : "";
        const bool editor = Foundation::EditorLogger::isInitialized();
        if (type == 0) {
            if (editor) {
                LOG_INFO_EDITOR("%s", safeMessage);
            } else {
                LOG_INFO("%s", safeMessage);
            }
        } else if (type == 1) {
            if (editor) {
                LOG_WARN_EDITOR("%s", safeMessage);
            } else {
                LOG_WARN("%s", safeMessage);
            }
        } else if (type == 2) {
            if (editor) {
                LOG_ERROR_EDITOR("%s", safeMessage);
            } else {
                LOG_ERROR("%s", safeMessage);
            }
        }
    }
} // namespace InternalCalls

namespace ExternalCalls {
    Clear clear = nullptr;
    InstantiateScript instantiateScript = nullptr;
    SetFieldValue setFieldValue = nullptr;
    InvokeUpdateAtScript invokeUpdateAtScript = nullptr;
    InvokeFixedUpdateAtScript invokeFixedUpdateAtScript = nullptr;
    InvokeLateUpdateAtScript invokeLateUpdateAtScript = nullptr;
    InvokeStartAtScript invokeStartAtScript = nullptr;
    InvokeApplicationFocusAtScript invokeApplicationFocusAtScript = nullptr;
    InvokeApplicationPauseAtScript invokeApplicationPauseAtScript = nullptr;
    InvokeBeginCollisionTouch invokeBeginCollisionTouch = nullptr;
    InvokeEndCollisionTouch invokeEndCollisionTouch = nullptr;
    InvokeBeginSensorOverlap invokeBeginSensorOverlap = nullptr;
    InvokeEndSensorOverlap invokeEndSensorOverlap = nullptr;
    EntityWillBeDeleted entityWillBeDeleted = nullptr;
    GetManifest getManifest = nullptr;
    UIUpdate ui_Update = nullptr;
    UIHandleEvent ui_HandleEvent = nullptr;
    UIWindowClosed ui_WindowClosed = nullptr;
    AsyncUpdate async_Update = nullptr;
    AsyncCancelAll async_CancelAll = nullptr;
    AsyncWaitAll async_WaitAll = nullptr;
} // namespace ExternalCalls

namespace {

    bool s_hostApiInitialized = false;
    ScriptHostApi s_hostApi;

    void initScriptHostApi() {
        if (s_hostApiInitialized) { return; }
        s_hostApi.abiVersion = Scripting::SCRIPT_ABI_VERSION;
        s_hostApi.application_Quit = InternalCalls::application_Quit;
        s_hostApi.application_GetWidth = InternalCalls::application_GetWidth;
        s_hostApi.application_GetHeight = InternalCalls::application_GetHeight;
        s_hostApi.application_GetTime = InternalCalls::application_GetTime;
        s_hostApi.application_IsCursorLocked = InternalCalls::application_IsCursorLocked;
        s_hostApi.application_SetCursorLocked = InternalCalls::application_SetCursorLocked;
        s_hostApi.application_GetPersistentDataPath = InternalCalls::application_GetPersistentDataPath;
        s_hostApi.world_Load = InternalCalls::world_Load;
        s_hostApi.world_FindByTag = InternalCalls::world_FindByTag;
        s_hostApi.world_FindAllByTag = InternalCalls::world_FindAllByTag;
        s_hostApi.world_CreateEntity = InternalCalls::world_CreateEntity;
        s_hostApi.world_DestroyEntity = InternalCalls::world_DestroyEntity;
        s_hostApi.skyComponent_SetAmbientColor = InternalCalls::skyComponent_SetAmbientColor;
        s_hostApi.skyComponent_SetAmbientIntensity = InternalCalls::skyComponent_SetAmbientIntensity;
        s_hostApi.input_IsKeyPressed = InternalCalls::input_IsKeyPressed;
        s_hostApi.input_IsKeyJustPressed = InternalCalls::input_IsKeyJustPressed;
        s_hostApi.input_IsMouseButtonPressed = InternalCalls::input_IsMouseButtonPressed;
        s_hostApi.input_IsMouseButtonJustPressed = InternalCalls::input_IsMouseButtonJustPressed;
        s_hostApi.input_GetMouseDeltaX = InternalCalls::input_GetMouseDeltaX;
        s_hostApi.input_GetMouseDeltaY = InternalCalls::input_GetMouseDeltaY;
        s_hostApi.input_GetTouchCount = InternalCalls::input_GetTouchCount;
        s_hostApi.input_GetTouch = InternalCalls::input_GetTouch;
        s_hostApi.entity_CreateComponent = InternalCalls::entity_CreateComponent;
        s_hostApi.entity_HasComponent = InternalCalls::entity_HasComponent;
        s_hostApi.entity_RemoveComponent = InternalCalls::entity_RemoveComponent;
        s_hostApi.entity_GetName = InternalCalls::entity_GetName;
        s_hostApi.transformComponent_GetPosition = InternalCalls::transformComponent_GetPosition;
        s_hostApi.transformComponent_SetPosition = InternalCalls::transformComponent_SetPosition;
        s_hostApi.transformComponent_Translate = InternalCalls::transformComponent_Translate;
        s_hostApi.transformComponent_GetRotationEuler = InternalCalls::transformComponent_GetRotationEuler;
        s_hostApi.transformComponent_SetRotationEuler = InternalCalls::transformComponent_SetRotationEuler;
        s_hostApi.transformComponent_GetRotation = InternalCalls::transformComponent_GetRotation;
        s_hostApi.transformComponent_SetRotation = InternalCalls::transformComponent_SetRotation;
        s_hostApi.transformComponent_RotateEuler = InternalCalls::transformComponent_RotateEuler;
        s_hostApi.transformComponent_GetScale = InternalCalls::transformComponent_GetScale;
        s_hostApi.transformComponent_SetScale = InternalCalls::transformComponent_SetScale;
        s_hostApi.spriteRendererComponent_GetColor = InternalCalls::spriteRendererComponent_GetColor;
        s_hostApi.spriteRendererComponent_SetColor = InternalCalls::spriteRendererComponent_SetColor;
        s_hostApi.spriteRendererComponent_GetMaterial = InternalCalls::spriteRendererComponent_GetMaterial;
        s_hostApi.spriteRendererComponent_SetMaterial = InternalCalls::spriteRendererComponent_SetMaterial;
        s_hostApi.spriteRendererComponent_GetTexture = InternalCalls::spriteRendererComponent_GetTexture;
        s_hostApi.spriteRendererComponent_SetTexture = InternalCalls::spriteRendererComponent_SetTexture;
        s_hostApi.spriteRendererComponent_SetCell = InternalCalls::spriteRendererComponent_SetCell;
        s_hostApi.meshComponent_GetMesh = InternalCalls::meshComponent_GetMesh;
        s_hostApi.meshComponent_SetMesh = InternalCalls::meshComponent_SetMesh;
        s_hostApi.meshComponent_SetMaterial = InternalCalls::meshComponent_SetMaterial;
        s_hostApi.directionalLightComponent_SetColor = InternalCalls::directionalLightComponent_SetColor;
        s_hostApi.directionalLightComponent_SetIntensity = InternalCalls::directionalLightComponent_SetIntensity;
        s_hostApi.directionalLightComponent_SetEnabled = InternalCalls::directionalLightComponent_SetEnabled;
        s_hostApi.cameraComponent_SetPostprocessingEnabled = InternalCalls::cameraComponent_SetPostprocessingEnabled;
        s_hostApi.cameraComponent_GetPostprocessingEnabled = InternalCalls::cameraComponent_GetPostprocessingEnabled;
        s_hostApi.cameraComponent_SetBloom = InternalCalls::cameraComponent_SetBloom;
        s_hostApi.cameraComponent_GetBloom = InternalCalls::cameraComponent_GetBloom;
        s_hostApi.material_SetFloatValue = InternalCalls::material_SetFloatValue;
        s_hostApi.material_SetVec4Value = InternalCalls::material_SetVec4Value;
        s_hostApi.material_SetTextureValue = InternalCalls::material_SetTextureValue;
        s_hostApi.texture_ReadPixelsRGBA8 = InternalCalls::texture_ReadPixelsRGBA8;
        s_hostApi.mesh_Create = InternalCalls::mesh_Create;
        s_hostApi.mesh_Update = InternalCalls::mesh_Update;
        s_hostApi.mesh_Delete = InternalCalls::mesh_Delete;
        s_hostApi.texture_CreateRGBA8 = InternalCalls::texture_CreateRGBA8;
        s_hostApi.texture_UpdateRGBA8 = InternalCalls::texture_UpdateRGBA8;
        s_hostApi.texture_Delete = InternalCalls::texture_Delete;
        s_hostApi.hostApiTable_Find = InternalCalls::hostApiTable_Find;
        s_hostApi.font_ReadData = InternalCalls::font_ReadData;
        s_hostApi.input_GetMousePosition = InternalCalls::input_GetMousePosition;
        s_hostApi.input_GetMouseScroll = InternalCalls::input_GetMouseScroll;
        s_hostApi.pointLightComponent_Set = InternalCalls::pointLightComponent_Set;
        s_hostApi.cameraComponent_SetFieldOfView = InternalCalls::cameraComponent_SetFieldOfView;
        s_hostApi.cameraComponent_GetFieldOfView = InternalCalls::cameraComponent_GetFieldOfView;
        s_hostApi.mesh_Read = InternalCalls::mesh_Read;
        s_hostApi.world_Instantiate = InternalCalls::world_Instantiate;
        s_hostApi.haptics_Play = InternalCalls::haptics_Play;
        s_hostApi.entity_SetMain = InternalCalls::entity_SetMain;
        s_hostApi.material_GetFloatValue = InternalCalls::material_GetFloatValue;
        s_hostApi.console_Log = InternalCalls::console_Log;
        GameUI::bindHostApi(s_hostApi);

        s_hostApiInitialized = true;
    }

} // namespace

void bindScriptPluginApi(const ScriptPluginApi *api) {
    if (!api || api->abiVersion != Scripting::SCRIPT_ABI_VERSION) {
        clearScriptPluginApi();
        return;
    }
    using namespace ExternalCalls;
    clear = api->clear;
    instantiateScript = api->instantiateScript;
    setFieldValue = api->setFieldValue;
    invokeUpdateAtScript = api->invokeUpdateAtScript;
    invokeFixedUpdateAtScript = api->invokeFixedUpdateAtScript;
    invokeLateUpdateAtScript = api->invokeLateUpdateAtScript;
    invokeStartAtScript = api->invokeStartAtScript;
    invokeApplicationFocusAtScript = api->invokeApplicationFocusAtScript;
    invokeApplicationPauseAtScript = api->invokeApplicationPauseAtScript;
    invokeBeginCollisionTouch = api->invokeBeginCollisionTouch;
    invokeEndCollisionTouch = api->invokeEndCollisionTouch;
    invokeBeginSensorOverlap = api->invokeBeginSensorOverlap;
    invokeEndSensorOverlap = api->invokeEndSensorOverlap;
    entityWillBeDeleted = api->entityWillBeDeleted;
    getManifest = api->getManifest;
    ui_Update = api->ui_Update;
    ui_HandleEvent = api->ui_HandleEvent;
    ui_WindowClosed = api->ui_WindowClosed;
    async_Update = api->async_Update;
    async_CancelAll = api->async_CancelAll;
    async_WaitAll = api->async_WaitAll;
    LOG_INFO("SCRIPT ENGINE: Inner functions binding done.");
}

void clearScriptPluginApi() {
    using namespace ExternalCalls;
    clear = nullptr;
    instantiateScript = nullptr;
    setFieldValue = nullptr;
    invokeUpdateAtScript = nullptr;
    invokeFixedUpdateAtScript = nullptr;
    invokeLateUpdateAtScript = nullptr;
    invokeStartAtScript = nullptr;
    invokeApplicationFocusAtScript = nullptr;
    invokeApplicationPauseAtScript = nullptr;
    invokeBeginCollisionTouch = nullptr;
    invokeEndCollisionTouch = nullptr;
    invokeBeginSensorOverlap = nullptr;
    invokeEndSensorOverlap = nullptr;
    entityWillBeDeleted = nullptr;
    getManifest = nullptr;
    ui_Update = nullptr;
    ui_HandleEvent = nullptr;
    ui_WindowClosed = nullptr;
    async_Update = nullptr;
    async_CancelAll = nullptr;
    async_WaitAll = nullptr;
}

void updateScriptAsync(uint32_t maxCompletions, double maxMilliseconds) {
    if (ExternalCalls::async_Update) { ExternalCalls::async_Update(maxCompletions, maxMilliseconds); }
}

void cancelAndWaitScriptAsync() {
    if (ExternalCalls::async_CancelAll) { ExternalCalls::async_CancelAll(); }
    if (ExternalCalls::async_WaitAll) { ExternalCalls::async_WaitAll(); }
}

const ScriptHostApi *getScriptHostApi() {
    initScriptHostApi();
    return &s_hostApi;
}

void freeScriptingResources() {
    // A dedicated allocator could be created for scripting so that the memory allocation is on
    // the engine side. On a reload of the dynamic library all the memory allocated by the
    // scripts could then be freed.
    s_scriptCreatedAssets.clear();
}

} // namespace Panda
