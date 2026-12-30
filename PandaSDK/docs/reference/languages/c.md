# C

The sources are `Scripts/<ProjectName>/src/**/*.c`, C11, with one header: `<PandaScript.h>`.

```c
#include <PandaScript.h>

typedef struct MoveScript {
    BBEntityHandle entity; // the entity the script is on: always the first member
    float speed;
    int32_t lives;
    float travelled; // what the script keeps for itself
} MoveScript;

static void moveScriptStart(void *instance) {
    MoveScript *self = instance;
    BBString name = bamboo_entity_api_get_name(self->entity);
    panda_log_info("%s starts with %d lives", name.bytes, self->lives);
    bamboo_string_release(name);
}

static void moveScriptUpdate(void *instance, float deltaTime) {
    MoveScript *self = instance;
    BBVec3 step = {self->speed * deltaTime, 0, 0};
    bamboo_transform_component_api_translate(self->entity, step);
    self->travelled += step.x;
}

PANDA_SCRIPT(MoveScript) {
    PANDA_FIELD(speed, FLOAT);
    PANDA_FIELD(lives, INTEGER);
    script->methods.start = moveScriptStart;
    script->methods.update = moveScriptUpdate;
}
```

- The structure is the script, its name is the name of the script. The build finds every
  `PANDA_SCRIPT(Name)`; nothing else registers it.
- `BBEntityHandle entity` is the first member, always.
- The engine zeroes the structure, writes `entity` and the fields, and frees it after `shutdown`:
  release there what the script allocated.
- `script->order = 5;` in the description: a lower order is called first, 0 is the usual one.

| `script->methods` | Function |
|---|---|
| `start`, `shutdown` | `void f(void *instance)` |
| `fixed_update`, `update`, `late_update` | `void f(void *instance, float time)` |
| `begin_collision_touch`, `end_collision_touch`<br>`begin_sensor_overlap`, `end_sensor_overlap` | `void f(void *instance, BBEntityHandle other)` |
| `on_application_focus`, `on_application_pause` | `void f(void *instance, bool on)` |

## Fields

| In `PANDA_SCRIPT` | Member |
|---|---|
| `PANDA_FIELD(lives, INTEGER)` | `int32_t` |
| `PANDA_FIELD(speed, FLOAT)` | `float` |
| `PANDA_FIELD(target, ENTITY)` | `BBEntityHandle` |
| `PANDA_FIELD(skin, TEXTURE)`; also `MATERIAL`, `MESH`, `WORLD`, `FONT` | `BBTextureHandle`, … |
| `PANDA_ASSET_FIELD(clip, BB_AUDIO_CLIP_HANDLE_ASSET_KIND)` | `BBAudioClipHandle`: an asset of a module |
| `PANDA_LIST_FIELD(levels, WORLD)`<br>`PANDA_ASSET_LIST_FIELD(clips, …)` | `PANDA_LIST(BBWorldHandle)`: `items`, `count` |

The items of a list are the engine's: read them, do not free them. A handle is a number and 0 names
nothing: `if (handle)`.

## The API

| C++ | C |
|---|---|
| `WorldAPI::findByTag("Player")` | `bamboo_world_api_find_by_tag(PANDA_TEXT("Player"))` |
| `TransformComponentAPI::setPosition(e, p)` | `bamboo_transform_component_api_set_position(e, p)` |
| `Input::isKeyPressed(Key::SPACE)` | `bamboo_input_is_key_pressed(BB_KEY_SPACE)` |
| `EntityAPI::getScript<Coin>(e)` | `PANDA_GET_SCRIPT(e, Coin)` |
| `Vec3(1, 2, 3)` | `(BBVec3){1, 2, 3}` |
| `LOG_INFO("%d", lives)` | `panda_log_info("%d", lives)`, also `…_warning`, `…_error` |
| `std::vector<EntityHandle>` | `BBEntityHandleList`: `items`, `count` |

- **Names.** `bamboo_<class>_<function>`, `BB<Type>`, `BB_<ENUM>_<VALUE>`. An overload says what more it
  takes: `bamboo_world_api_instantiate_position(original, position)`. There are no defaults: the comment
  in the header names them.
- **Text in**: `PANDA_TEXT("literal")`, `PANDA_STRING(zeroTerminated)`.
- **Text and lists out** are yours: `bamboo_string_release(name)`, `bamboo_list_release(found.items)`.
- **A pointer parameter** is a place the function writes to: `bamboo_input_try_get_touch(0, &touch)`.
- **Another script** is a `Coin *`, or `NULL` when the entity has none. Declare its structure in a
  header both sources include. It ends with its entity: do not keep the pointer.
- **A refused call** does nothing and returns zero; the log says what was refused. To ask in the code:
  `bamboo_error_take(NULL) != BB_ERROR_NONE`.
- **Threads.** Everything runs on the thread of the scripts. `bamboo_async_run(desc, work, complete)`
  runs `work` on another one: it may call `bamboo_math_…`, the log and the context of its job. Free the
  shared context in `complete.release`.

## Interface

`PU<Type>`, `pandaui_<class>_<function>`: `view.alpha = 0.5` of UIKit is
`pandaui_view_set_alpha(view, 0.5f)`. What the views are: [Interface](../interface.md).

```c
#include <PandaScript.h>

typedef struct Menu {
    BBEntityHandle entity;
    BBWorldHandle firstLevel;
} Menu;

static void menuPlay(void *context, PUButton *sender) {
    Menu *self = context;
    (void)sender;
    bamboo_world_api_load(self->firstLevel);
}

static void menuShow(PUView *view) {
    PUWindow *window = pandaui_window_main();
    pandaui_window_set_root_view(window, view);
    pandaui_window_release(window);
}

static void menuStart(void *instance) {
    Menu *self = instance;
    PULabel *title = pandaui_label_create_with_text(PANDA_TEXT("Hello"));
    pandaui_label_set_font(title, pandaui_font_bold_system_font(28));
    pandaui_label_set_text_alignment(title, PU_TEXT_ALIGNMENT_CENTER);
    PUButton *play = pandaui_button_create_with_title(PANDA_TEXT("Play"));
    pandaui_button_set_on_click(play, (PUButtonCallback){.context = self, .invoke = menuPlay});

    PUStackView *column = pandaui_stack_view_vertical(12);
    pandaui_layout_set_padding(pandaui_as_view(column), 24);
    pandaui_stack_view_add_arranged_subview(column, pandaui_as_view(title));
    pandaui_stack_view_add_arranged_subview(column, pandaui_as_view(play));
    menuShow(pandaui_as_view(column));
    // The window holds the column from here on, and the column what is in it.
    pandaui_view_release(pandaui_as_view(title));
    pandaui_view_release(pandaui_as_view(play));
    pandaui_view_release(pandaui_as_view(column));
}

static void menuShutdown(void *instance) {
    (void)instance;
    menuShow(NULL);
}

PANDA_SCRIPT(Menu) {
    PANDA_FIELD(firstLevel, WORLD);
    script->methods.start = menuStart;
    script->methods.shutdown = menuShutdown;
}
```

- What a function returns is yours: release it once. What you pass is lent. A view lives while
  something holds it.
- Up to a base class: `pandaui_as_view(label)`, `pandaui_as_control(button)`. Down, or `NULL`:
  `pandaui_view_as_label(view)`.
- A callback has a `context`, and a `release` for a context allocated for it.
- `pandaui_animate(animation, changes, completion)` animates what `changes` sets.

## A view of your own

A `View` with a table of your methods. A method gets `self`, then the view; an entry you leave out is
the one of `View`.

```c
#include <PandaScript.h>
#include <stdlib.h>

// A meter: a bar that a press sets. What the view keeps is the `self` its methods are given.
typedef struct Meter {
    float value; // from 0 to 1
} Meter;

static PUSize meterSize(void *self, PUView *view) {
    (void)self, (void)view;
    return (PUSize){160, 12};
}

static void meterDraw(void *self, PUView *view, PURect bounds) {
    const Meter *meter = self;
    PUContext *context = pandaui_view_get_context(view);
    const PUCornerRadii radii = pandaui_corner_radii_create(bounds.size.height / 2);
    pandaui_ui_renderer_draw_rounded_rect(context, bounds, radii, (PUColor){1, 1, 1, 0.15f});
    bounds.size.width *= meter->value;
    pandaui_ui_renderer_draw_rounded_rect(context, bounds, radii, (PUColor){0.25f, 0.62f, 0.98f, 1});
}

static bool meterDown(void *self, PUView *view, PUPointerEvent *event) {
    Meter *meter = self;
    const float width = pandaui_view_get_bounds(view).size.width;
    const float share = pandaui_pointer_event_location_in_view(*event, view).x / width;
    meter->value = share < 0 ? 0 : share > 1 ? 1 : share;
    pandaui_view_set_needs_display(view);
    return true;
}

static const PUViewMethods meterMethods = {
    .intrinsic_content_size = meterSize,
    .pointer_down = meterDown,
    .draw = meterDraw,
};

static PUView *meterCreate(float value) {
    Meter *meter = malloc(sizeof(Meter));
    if (meter == NULL) {
        return NULL;
    }
    meter->value = value;
    // The view owns the meter from here on: `free` is called with it when the view goes.
    return pandaui_view_create_with_methods(&meterMethods, meter, free);
}
```

- The view owns `self` and calls the last argument (`free`) when it goes.
- `pandaui_view_base_<method>(view, …)` is the method of the class, for the rest of the work.
- A button of your own: `pandaui_view_begin_with_methods(&methods, self, release);`, then make the
  button as usual. Its states are in the table too (`set_highlighted`).

## Building

It needs a C compiler and nothing else. New files in `src/` are found by the next build. `.clangd`
points a language server at the build; `scripts/format_code.sh` formats the sources. A library is added in
`Scripts/<ProjectName>/CMakeLists.txt`: [Building scripts](../build.md).
