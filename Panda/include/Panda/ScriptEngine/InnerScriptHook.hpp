#pragma once

#include "Panda/ScriptEngine/ABI/ScriptApi.hpp"

#include <cstdint>
#include <entt/entt.hpp>

namespace Panda {

class Entity;

// A script names an entity, a component, an asset by what it was given: an entity may be deleted by
// then, a field left empty, the component of another entity. Such a mistake does not take the engine
// down: the call does nothing, and the log says it. For the calls of the core and for the tables of
// the modules (ScriptHostApis).

// The entity of the running world; invalid — there is none.
Entity resolveScriptEntity(Handle entityHandle);
// The entity a call about one of its components means (entt::type_hash<Component>::value()); invalid —
// there is none, or it has no such component.
Entity resolveScriptEntity(Handle entityHandle, entt::id_type component);
// A mistake of a script, to the log: a call may come every frame, so one message is said once in a
// run of the game (forgetScriptMistakes begins the next one).
void logScriptMistake(const char *format, ...);
void forgetScriptMistakes();

namespace ExternalCalls {
    using Clear = Scripting::ClearFn;
    extern Clear clear;

    using InstantiateScript = Scripting::InstantiateScriptFn;
    extern InstantiateScript instantiateScript;

    using SetFieldValue = Scripting::SetFieldValueFn;
    extern SetFieldValue setFieldValue;

    using InvokeUpdateAtScript = Scripting::InvokeUpdateAtScriptFn;
    extern InvokeUpdateAtScript invokeUpdateAtScript;

    using InvokeFixedUpdateAtScript = Scripting::InvokeFixedUpdateAtScriptFn;
    extern InvokeFixedUpdateAtScript invokeFixedUpdateAtScript;

    using InvokeLateUpdateAtScript = Scripting::InvokeLateUpdateAtScriptFn;
    extern InvokeLateUpdateAtScript invokeLateUpdateAtScript;

    using InvokeStartAtScript = Scripting::InvokeStartAtScriptFn;
    extern InvokeStartAtScript invokeStartAtScript;

    using InvokeApplicationFocusAtScript = Scripting::InvokeApplicationFocusAtScriptFn;
    extern InvokeApplicationFocusAtScript invokeApplicationFocusAtScript;

    using InvokeApplicationPauseAtScript = Scripting::InvokeApplicationPauseAtScriptFn;
    extern InvokeApplicationPauseAtScript invokeApplicationPauseAtScript;

    using InvokeBeginCollisionTouch = Scripting::InvokeBeginCollisionTouchFn;
    extern InvokeBeginCollisionTouch invokeBeginCollisionTouch;

    using InvokeEndCollisionTouch = Scripting::InvokeEndCollisionTouchFn;
    extern InvokeEndCollisionTouch invokeEndCollisionTouch;

    using InvokeBeginSensorOverlap = Scripting::InvokeBeginSensorOverlapFn;
    extern InvokeBeginSensorOverlap invokeBeginSensorOverlap;

    using InvokeEndSensorOverlap = Scripting::InvokeEndSensorOverlapFn;
    extern InvokeEndSensorOverlap invokeEndSensorOverlap;

    using EntityWillBeDeleted = Scripting::EntityWillBeDeletedFn;
    extern EntityWillBeDeleted entityWillBeDeleted;

    using GetManifest = Scripting::GetManifestFn;
    extern GetManifest getManifest;

    using UIUpdate = Scripting::UIUpdateFn;
    extern UIUpdate ui_Update;
    using UIHandleEvent = Scripting::UIHandleEventFn;
    extern UIHandleEvent ui_HandleEvent;
    using UIWindowClosed = Scripting::UIWindowClosedFn;
    extern UIWindowClosed ui_WindowClosed;

    using AsyncUpdate = Scripting::AsyncUpdateFn;
    extern AsyncUpdate async_Update;
    using AsyncCancelAll = Scripting::AsyncCancelAllFn;
    extern AsyncCancelAll async_CancelAll;
    using AsyncWaitAll = Scripting::AsyncWaitAllFn;
    extern AsyncWaitAll async_WaitAll;
} // namespace ExternalCalls

// Applies finished script background tasks on the main thread. Called once per frame
// while the scripts are being updated.
void updateScriptAsync(uint32_t maxCompletions, double maxMilliseconds);

// Cancels the script background tasks and waits for the workers. Mandatory before the script
// instances are destroyed (play mode stop) and before the module is unloaded: otherwise a
// worker or a deferred completion would execute code that no longer exists.
void cancelAndWaitScriptAsync();

const ScriptHostApi *getScriptHostApi();
void bindScriptPluginApi(const ScriptPluginApi *api);
void clearScriptPluginApi();
void freeScriptingResources();

} // namespace Panda
