#include "Panda/GameLogic/Systems/ScriptSystem.hpp"

#include "Panda/GameLogic/GameContext.hpp"
#include "Panda/GameLogic/World.hpp"
#include "Panda/ScriptEngine/InnerScriptHook.hpp" // updateScriptAsync, cancelAndWaitScriptAsync, forgetScriptMistakes

#include <algorithm>
#include <map>
#include <optional>
#include <vector>

namespace Panda::ScriptSystem {

namespace {

    // Per-frame budget for applying background script tasks: otherwise a batch of completed tasks
    // causes a frame spike.
    constexpr uint32_t ASYNC_MAX_COMPLETIONS_PER_FRAME = 32;
    constexpr double ASYNC_MAX_MILLISECONDS_PER_FRAME = 2.0;

    // All script containers of live entities in class order (stable — within a
    // class it is the order of the registry entities).
    std::vector<ExternalScript *> inExecutionOrder(World &world) {
        std::vector<ExternalScript *> scripts;
        auto view = world.getAllEntitiesWith<ScriptListComponent>();
        for (auto entityHandle : view) {
            if (!world.isValidEntt(entityHandle)) { continue; }
            for (ExternalScript &container : view.get<ScriptListComponent>(entityHandle).scripts) {
                scripts.emplace_back(&container);
            }
        }
        std::stable_sort(scripts.begin(), scripts.end(), [](const ExternalScript *lhs, const ExternalScript *rhs) {
            return lhs->getOrder() < rhs->getOrder();
        });
        return scripts;
    }

} // namespace

namespace {

    // What the containers of a world hold that the classes of the loaded scripts have no field
    // for: whether it is kept — asked of the disk once, when there is something to ask for —,
    // and how many values of a field it is, for one line of the log each.
    struct Leftovers {
        std::optional<bool> kept;
        std::map<std::string, int> values;

        bool keep(const ExternalScript &container, const ScriptField &field) {
            if (!kept) {
                const ScriptEngine *scriptEngine = GameContext::getScriptEngine();
                kept = scriptEngine != nullptr && scriptEngine->isOutdated();
            }
            values[container.getName() + "." + field.name] += 1;
            return *kept;
        }

        void log() const {
            constexpr const char *KEPT = "The scripts changed since they were built, and the build has no field %s: "
                                         "its values (%d) are kept until the next one.";
            constexpr const char *DROPPED = "The scripts have no field %s any more: its values (%d) are dropped.";
            for (const auto &[field, count] : values) {
                LOG_INFO_EDITOR(kept.value_or(false) ? KEPT : DROPPED, field.c_str(), count);
            }
        }
    };

    // The value can be the value of the field: one of its type, or a list of them where the field
    // is a list. So is a reference to an asset of its kind — the world file does not hold the
    // kind, so a field that comes from a file takes it from the class.
    bool fits(const ScriptField &field, const ScriptFieldManifest &fieldManifest) {
        const bool otherKind = !field.kind.empty() && field.kind != fieldManifest.kind;
        return field.type == fieldManifest.type && field.isList() == fieldManifest.list && !otherKind;
    }

    // The script containers of one entity against the manifest of the loaded scripts.
    void syncEntity(Entity entity, const ScriptBundleManifest &manifest, Leftovers &leftovers) {
        for (ExternalScript &container : entity.getComponent<ScriptListComponent>().scripts) {
            const ScriptClassManifest &clazz = manifest.getClass(container.getName().c_str());
            if (!clazz) {
                LOG_ERROR_EDITOR(
                    "The entity %s has the script %s, which the built scripts do not have. Build the scripts and reload.",
                    entity.getName().c_str(), container.getName().c_str()
                );
                continue;
            }
            container.setOrder(clazz.order);
            std::vector<ScriptField> &fields = container.getFields();
            for (auto field = fields.begin(); field != fields.end();) {
                const ScriptFieldManifest fieldManifest = clazz.getField(field->name.c_str());
                field->inBuild = fieldManifest && fits(*field, fieldManifest);
                if (!field->inBuild && !leftovers.keep(container, *field)) {
                    if (!fieldManifest) {
                        field = fields.erase(field);
                        continue;
                    }
                    // The class decides what the field is: a field of another type starts anew.
                    field->type = fieldManifest.type;
                    field->value = defaultScriptFieldValue(fieldManifest.type, fieldManifest.list);
                    field->inBuild = true;
                }
                if (field->inBuild) {
                    field->fieldId = fieldManifest.handle;
                    field->kind = fieldManifest.kind;
                }
                ++field;
            }
            for (auto &fieldManifest : clazz.fields) {
                if (container.hasField(fieldManifest.name.c_str())) { continue; }
                container.addField(ScriptField(
                    0,
                    fieldManifest.handle,
                    fieldManifest.name,
                    fieldManifest.type,
                    defaultScriptFieldValue(fieldManifest.type, fieldManifest.list),
                    fieldManifest.kind
                ));
            }
        }
    }

    // The script instances of one entity, with the values of their fields.
    void instantiateEntity(Entity entity) {
        const UUID entityId = entity.getId();
        for (ExternalScript &container : entity.getComponent<ScriptListComponent>().scripts) {
            const Handle scriptInstanceId = ExternalCalls::instantiateScript(entityId, container.getName().c_str());
            if (!scriptInstanceId) {
                LOG_ERROR_EDITOR("The script %s could not be created: the built scripts have no class of that name. Build the scripts and reload.", container.getName().c_str());
                continue;
            }
            container.bind(entityId, scriptInstanceId);
            for (ScriptField &field : container.getFields()) { container.applyField(field); }
        }
    }

    // The containers of the given entities in class order.
    std::vector<ExternalScript *> inExecutionOrder(const std::vector<Entity> &entities) {
        std::vector<ExternalScript *> scripts;
        for (Entity entity : entities) {
            if (!entity.isValid()) { continue; }
            for (ExternalScript &container : entity.getComponent<ScriptListComponent>().scripts) {
                scripts.emplace_back(&container);
            }
        }
        std::stable_sort(scripts.begin(), scripts.end(), [](const ExternalScript *lhs, const ExternalScript *rhs) {
            return lhs->getOrder() < rhs->getOrder();
        });
        return scripts;
    }

} // namespace

void syncWithManifest(World &world) {
    ScriptEngine *scriptEngine = GameContext::getScriptEngine();
    if (!scriptEngine || !scriptEngine->isLoaded()) { return; }
    auto view = world.getAllEntitiesWith<ScriptListComponent>();
    const ScriptBundleManifest manifest = scriptEngine->getManifest();
    Leftovers leftovers;
    for (auto entityHandle : view) {
        if (!world.isValidEntt(entityHandle)) { continue; }
        syncEntity(world.entity(entityHandle), manifest, leftovers);
    }
    leftovers.log();
}

void instantiate(World &world) {
    ScriptEngine *scriptEngine = GameContext::getScriptEngine();
    if (!scriptEngine || !scriptEngine->isLoaded()) { return; }
    auto view = world.getAllEntitiesWith<ScriptListComponent>();
    for (auto entityHandle : view) {
        if (!world.isValidEntt(entityHandle)) { continue; }
        instantiateEntity(world.entity(entityHandle));
    }
}

void instantiate(World &, const std::vector<Entity> &entities) {
    ScriptEngine *scriptEngine = GameContext::getScriptEngine();
    if (!scriptEngine || !scriptEngine->isLoaded()) { return; }
    // The entities came from elsewhere — a world, a copy made in another build of the scripts:
    // their containers follow the classes that are loaded now, like those of a world at its load.
    // The disk is not asked, nor the log told: a running world is not saved, and a game may make
    // entities every frame.
    const ScriptBundleManifest manifest = scriptEngine->getManifest();
    Leftovers leftovers{.kept = false, .values = {}};
    for (Entity entity : entities) {
        if (!entity.isValid() || entity.getComponent<ScriptListComponent>().scripts.empty()) { continue; }
        syncEntity(entity, manifest, leftovers);
        instantiateEntity(entity);
    }
}

void start(const std::vector<Entity> &entities) {
    for (ExternalScript *script : inExecutionOrder(entities)) {
        if (script->isBound()) { script->invokeStart(); }
    }
}

void shutdown(World &world) {
    // Workers and deferred completions hold references to script instances, so
    // they are stopped before the instances are removed.
    cancelAndWaitScriptAsync();
    if (ExternalCalls::clear) { ExternalCalls::clear(); } // a world may run with no scripts loaded
    auto view = world.getAllEntitiesWith<ScriptListComponent>();
    for (auto entityHandle : view) {
        if (!world.isValidEntt(entityHandle)) { continue; }
        for (ExternalScript &container : view.get<ScriptListComponent>(entityHandle).scripts) {
            container.unbind();
        }
    }
    forgetScriptMistakes(); // the next run says them again
}

void start(World &world) {
    for (ExternalScript *script : inExecutionOrder(world)) { script->invokeStart(); }
}

void fixedUpdate(World &world, double stepTime) {
    for (ExternalScript *script : inExecutionOrder(world)) { script->invokeFixedUpdate(stepTime); }
}

void update(World &world, double deltaTime) {
    updateScriptAsync(ASYNC_MAX_COMPLETIONS_PER_FRAME, ASYNC_MAX_MILLISECONDS_PER_FRAME);
    for (ExternalScript *script : inExecutionOrder(world)) { script->invokeUpdate(deltaTime); }
}

void lateUpdate(World &world, double deltaTime) {
    for (ExternalScript *script : inExecutionOrder(world)) { script->invokeLateUpdate(deltaTime); }
}

void applicationFocus(World &world, bool focused) {
    if (!world.isRunning()) { return; }
    for (ExternalScript *script : inExecutionOrder(world)) { script->invokeApplicationFocus(focused); }
}

void applicationPause(World &world, bool paused) {
    if (!world.isRunning()) { return; }
    for (ExternalScript *script : inExecutionOrder(world)) { script->invokeApplicationPause(paused); }
}

} // namespace Panda::ScriptSystem
