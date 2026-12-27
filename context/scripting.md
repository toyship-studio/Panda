# Scripts

Bamboo (`PandaSDK/include/Bamboo`) is the API of a game; its host in the engine is
`Panda/src/Panda/ScriptEngine`. For users: `PandaSDK/docs/start/script.md` and
`PandaSDK/docs/reference/scripts.md`. The languages other than C++: `bindings.md`.

## How the code of a game runs

- In the editor it is a shared library. `ScriptEngine::reload` loads a shadow copy, so the original
  can be built again while the editor runs. In an exported game the same sources are compiled into
  the executable (`ScriptEngine::loadStatic`). Both go through one entry point,
  `pandaLoadScriptBundle`, and the same tables.
- Everything of a script happens in the running world (`world.md`, "Worlds of a process").

## The ABI

- Two flat tables of functions, `ScriptPluginApi` of the bundle and `ScriptHostApi` of the engine
  (`Panda/ScriptEngine/ABI/ScriptApi.hpp`; "plugin" there is the bundle). The sides are
  `InnerScriptHook` and `OuterScriptHook`.
- A change of a layout raises `SCRIPT_ABI_VERSION`, and the engine refuses a bundle of another
  version. Nothing older is supported. `PandaUI::DrawCommand` crosses too: a change of it counts.
- Only the data of a frame, events and handles cross. PandaUI is linked into the bundle as it is.
- Scripts will not depend on the engine in C++: the flat ABI makes the reload reliable, keeps the SDK
  small and tolerant of compilers, keeps the engine sources out of a game, and lets other languages
  in.
- A module adds a table of its own without touching the layout: `Extensions::scriptHostApis`, found
  by name and version (`hostApiTable_Find`). No such table — the calls of the module answer `false`.
- **A mistake of a script never takes the engine down.** A call about an entity, a component or an
  asset that is not there does nothing, answers zeros, and is logged once in a run
  (`logScriptMistake`). An entity is resolved by `resolveScriptEntity`, in the tables of modules too.

## Order

- `start`; `fixedUpdate` before every step of the physics, the place for forces; `update`;
  `lateUpdate`, where a camera follows.
- Scripts go by the `order` of `REGISTER_SCRIPT(Class, order)`, then as the registry has them.
- A press is one press: `Input::isKeyJustPressed` answers per frame, and among the steps of a frame
  to the first only.

## Fields

- **The values are the world's.** The initializer in the class is not a default. An edit in the
  inspector during play reaches the instance at once; what a script changes itself is not read back.
- A field is a value or a list (`std::vector`) of one type: a number, an entity or an asset. A kind of
  a module is the type `ASSET` with the name of the kind (`BAMBOO_ASSET_HANDLE`).
- **Only a build that is up to date speaks for the class.** While the scripts are behind
  (`ScriptEngine::isOutdated`) a value the build has no field for stays in the world and is named in
  the inspector; after a build it goes. So a pull that brings a field and its value loses neither.
- **A script gets an asset from a field, never from a number**: the handles have no public
  constructor. This is what lets the cook find every asset of a game in its files (`export.md`).

## Jobs of a script

- The scheduler lives in the bundle: two workers, made when first asked. The engine only drives it by
  `async_Update`, `async_CancelAll` and `async_WaitAll`.
- Completions run before the `update` of the scripts, within a budget. Stop and the unloading of the
  library cancel and wait first: afterwards no code of the bundle runs anywhere. A long job that does
  not ask `isCanceled` holds them up.
- `Bamboo::Net` goes first in each hook: its sockets close before the scheduler goes.
- Bamboo is for the main thread. `requireMainThreadApi` stops a call from a worker: a failure in a
  debug build, nothing done in a release.

`BambooAsyncSmoke` holds the jobs, the tours of the languages hold the API (`bindings.md`, "Checks").

## Open items

- `requireMainThreadApi` guards the risky calls only.
