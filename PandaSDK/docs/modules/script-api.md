# An API for scripts

Scripts are built apart from the engine. Between them is a table of plain C functions.

**The table**, in `engine/include/`:

```cpp
constexpr const char *BEACONS_API = "beacons";
constexpr uint32_t BEACONS_API_VERSION = 1;

struct BeaconsHostApi final {
    uint32_t version = BEACONS_API_VERSION;
    uint32_t (*flash)(Handle entity, float seconds) = nullptr;
};
```

**The engine side** fills it:

```cpp
uint32_t flash(Scripting::Handle handle, float seconds) {
    Entity entity = resolveScriptEntity(handle, entt::type_hash<BeaconComponent>::value());
    if (!entity.isValid()) { return 0; } // the log has said why
    // …
    return 1;
}

const Scripting::BeaconsHostApi table{.flash = flash};
extensions.scriptHostApis.add({Scripting::BEACONS_API, Scripting::BEACONS_API_VERSION, &table});
```

**The script side**, in `sdk/src/Bamboo/`, is what a game includes:

```cpp
bool BeaconAPI::flash(EntityHandle entity, float seconds) {
    if (!Internal::requireMainThreadApi("BeaconAPI::flash")) { return false; }
    static const auto *api = static_cast<const Panda::Scripting::BeaconsHostApi *>(
        Panda::ExternalCalls::hostApiTable_Find(Panda::Scripting::BEACONS_API, Panda::Scripting::BEACONS_API_VERSION)
    );
    return api != nullptr && api->flash(entity.id, seconds) != 0; // null: the game has no such module
}
```

- Numbers, pointers to numbers, flat structs. Nothing of `std::`, no engine types.
- A mistake of a script is a line in the log and a zero, never a crash.
- An asset comes from a field or a component, never as a path: that is how the export finds it.
  `BAMBOO_ASSET_HANDLE(RouteHandle, "route");` makes a field for a [kind of yours](asset-kinds.md).
- The table changed? The version changes.

Then name the header for [the other languages](bindings.md).
