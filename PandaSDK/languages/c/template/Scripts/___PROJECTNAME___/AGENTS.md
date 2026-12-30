# The scripts of ___PROJECTNAME___: C

The scripts of the game are C (C11): every `src/**/*.c`, built with `<PandaScript.h>` of the
PandaSDK, which brings the game API (`CBamboo/CBamboo.h`) and the interface of the game
(`CPandaUI/CPandaUI.h`). In `.Panda/sdk/docs/reference/`: how all of it is written in C —
`languages/c.md`; when each method is called and what a field may be — `scripts.md`, `fields.md`.

```c
#include <PandaScript.h>

typedef struct MoveScript {
    BBEntityHandle entity; // the entity the script is on: always the first member
    float speed;
    BBEntityHandle target;
    PANDA_LIST(BBTextureHandle) frames;
} MoveScript;

static void moveScriptUpdate(void *instance, float deltaTime) {
    MoveScript *self = instance;
    BBVec3 step = {self->speed * deltaTime, 0, 0};
    bamboo_transform_component_api_translate(self->entity, step);
}

PANDA_SCRIPT(MoveScript) {
    PANDA_FIELD(speed, FLOAT);
    PANDA_FIELD(target, ENTITY);
    PANDA_LIST_FIELD(frames, TEXTURE);
    script->methods.update = moveScriptUpdate;
}
```

- A structure described with `PANDA_SCRIPT` is a script: its name is the `name` of the script in
  a world. Its first member is `BBEntityHandle entity`; the engine makes the structure zeroed
  and writes `entity` and the fields. Nothing else registers it: the build lists the
  `PANDA_SCRIPT`s of the sources. A file added to `src/` is compiled by the next build.
- `PANDA_FIELD(member, KIND)` publishes a member: the inspector shows it and a world keeps it.
  The kinds: `INTEGER` (`int32_t`), `FLOAT` (`float`), `ENTITY`, `TEXTURE`, `MATERIAL`, `WORLD`,
  `FONT`, `MESH` (the handle of that name); `PANDA_ASSET_FIELD(member, kind)` is a handle of a
  module. A list is a `PANDA_LIST(Type)` member named with `PANDA_LIST_FIELD` or
  `PANDA_ASSET_LIST_FIELD`: its `items` and `count` are the engine's.
- The methods are functions given to `script->methods` in the body of `PANDA_SCRIPT` (`start`,
  `fixed_update`, `update`, `late_update`, `begin_collision_touch`, `end_collision_touch`,
  `begin_sensor_overlap`, `end_sensor_overlap`, `on_application_focus`, `on_application_pause`,
  `shutdown`), each called with the structure as `instance`; `script->order` says which scripts
  are called first.
- The API has the names of the C++ API in snake case with the prefix of the library:
  `Bamboo::WorldAPI::findByTag("Player")` is `bamboo_world_api_find_by_tag(PANDA_TEXT("Player"))`.
  A string goes in as its bytes and their count (`PANDA_TEXT`, `PANDA_STRING`); what a function
  returns for the caller to own is released by the function its type names (the comments of the
  headers say which). `panda_log_info`, `panda_log_warning`, `panda_log_error` write the log of
  the game as `printf` does.
- The script of another entity is `PANDA_GET_SCRIPT(entity, Coin)`: a `Coin *`, or `NULL` when the
  entity has none. Its structure is declared in a header both sources include.
- The interface of the game is views of PandaUI, a library made after UIKit: its classes, their
  names and what they mean are those of UIKit, and what is `view.alpha = 0.5` there is
  `pandaui_view_set_alpha(view, 0.5f)` here. The root view is given to the window in `start` and
  taken back in `shutdown`: `pandaui_window_set_root_view(window, view)` (`interface.md` of the
  same folder).
- A library the scripts use is added in the `CMakeLists.txt` of this folder,
  `target_link_libraries(Scripts PRIVATE <library>)`: the editor and the exported game build the
  scripts by it. A static one: an export does not copy a dynamic library into the game. The game
  itself is described by `Export/CMakeLists.txt`.
- `.clangd` (the root of the project) points a language server at `cmake-build-debug`, which the
  first build writes. `scripts/format_code.sh` lays out the sources by `.clang-format`.
