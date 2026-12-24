# Scripts in C

A project whose `"language"` is `c` (`.Panda/project.json`) is written in C: its scripts, the
screens of the game and every other source of it. What a script and a field are, when each
method is called and what the inspector does with a field is said in [Scripting](scripting.md),
and holds here word for word; this page is how it is written in C.

The sources are `Scripts/<ProjectName>/src/**/*.c`, C11, built with one header of the PandaSDK,
`<PandaScript.h>`. It brings the game API (`CBamboo/CBamboo.h`) and the interface of a game
(`CPandaUI/CPandaUI.h`).

## A script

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

- A structure described with `PANDA_SCRIPT` is a script, and the name of the structure is the
  `name` of the script in a world. Nothing else registers it: the build reads the sources for
  `PANDA_SCRIPT(Name)` and tells the engine of every one.
- The first member is `BBEntityHandle entity`, the entity the script is on; a structure that
  begins with anything else does not compile.
- The engine makes the structure, zeroed, for an entity that has the script, writes `entity`
  and the fields, and frees it after `shutdown`. What a script allocates it releases in its
  `shutdown`.
- The body of `PANDA_SCRIPT` is a function that is given `script`: it names the fields, the
  methods and the order of the class. It runs once, when the engine takes the library — not for
  every entity.
- The methods are functions given to `script->methods`, each called with the structure as
  `instance`; all are optional:

  | Member of `script->methods` | The function |
  | --- | --- |
  | `start`, `shutdown` | `void f(void *instance)` |
  | `fixed_update` | `void f(void *instance, float stepTime)` |
  | `update`, `late_update` | `void f(void *instance, float deltaTime)` |
  | `begin_collision_touch`, `end_collision_touch` | `void f(void *instance, BBEntityHandle other)` |
  | `begin_sensor_overlap`, `end_sensor_overlap` | `void f(void *instance, BBEntityHandle sensor)` |
  | `on_application_focus` | `void f(void *instance, bool focused)` |
  | `on_application_pause` | `void f(void *instance, bool paused)` |

- The scripts of a lower order are called first: `script->order = 5;`. The order is 0 unless a
  class says otherwise.

## Fields

`PANDA_FIELD(member, KIND)` publishes a member of the structure: it appears in the inspector and
gets its value from the world.

| Kind | The member |
| --- | --- |
| `INTEGER` | `int32_t` |
| `FLOAT` | `float` |
| `ENTITY` | `BBEntityHandle`, an entity of the world |
| `TEXTURE`, `MATERIAL`, `MESH`, `WORLD`, `FONT` | the handle of the asset: `BBTextureHandle`, `BBMaterialHandle`, `BBMeshHandle`, `BBWorldHandle`, `BBFontHandle` |

```c
typedef struct Spawner {
    BBEntityHandle entity;
    float period;
    BBEntityHandle target;
    BBWorldHandle enemy;
    BBAudioClipHandle clip;
    PANDA_LIST(BBWorldHandle) levels;
    PANDA_LIST(float) delays;
} Spawner;

PANDA_SCRIPT(Spawner) {
    PANDA_FIELD(period, FLOAT);
    PANDA_FIELD(target, ENTITY);
    PANDA_FIELD(enemy, WORLD);
    PANDA_ASSET_FIELD(clip, BB_AUDIO_CLIP_HANDLE_ASSET_KIND); // an asset of a kind a module brings
    PANDA_LIST_FIELD(levels, WORLD);                          // a list of any of them
    PANDA_LIST_FIELD(delays, FLOAT);
}
```

- A list is a member `PANDA_LIST(Type)` named with `PANDA_LIST_FIELD` (`PANDA_ASSET_LIST_FIELD`
  for the handles of a module). It has `items` and `count`:
  `for (size_t i = 0; i < self->levels.count; i++) use(self->levels.items[i]);`. The items are
  the engine's: a script reads them and does not free or replace them.
- The inspector shows `period` as Period and `baseColor` as Base Color. The world is the only
  source of the value: the engine writes every field before `start`, and a field the world does
  not list is zero.
- A member of another type than its kind holds does not compile. The handles are all numbers of
  32 bits, though: the compiler does not tell a texture from an entity, the kind of the field
  does.
- A handle of an asset comes from a field and from nowhere else. 0 names nothing: `if (handle)`
  asks whether a handle names anything.

## The API

The API is the C++ API of [Scripting](scripting.md) and of the headers, in the form of C:

| C++ | C |
| --- | --- |
| `WorldAPI::findByTag("Player")` | `bamboo_world_api_find_by_tag(PANDA_TEXT("Player"))` |
| `TransformComponentAPI::setPosition(entity, position)` | `bamboo_transform_component_api_set_position(entity, position)` |
| `Input::isKeyPressed(Key::SPACE)` | `bamboo_input_is_key_pressed(BB_KEY_SPACE)` |
| `Vec3(1, 2, 3)` | `(BBVec3){1, 2, 3}` |
| `LOG_INFO("lives: %d", lives)` | `panda_log_info("lives: %d", lives)` |
| `std::vector<EntityHandle>` | `BBEntityHandleList`: `items` and `count` |

- A function is `bamboo_<class>_<function>` in snake case, a type `BB<Name>`, a value of an
  enumeration `BB_<ENUM>_<VALUE>`. Of the functions C++ overloads the first has the plain name
  and the others say what they take that it does not: `bamboo_world_api_instantiate(original)`,
  `bamboo_world_api_instantiate_position(original, position)`,
  `bamboo_world_api_instantiate_world_position(world, position)`. Every argument is written: C
  has no defaults, and where C++ has one the comment of the function names it
  (`// The defaults: fade_seconds 0.02.`). The header is the list, and its comments are those of
  the C++ API.
- A string goes in as its bytes and their count: `PANDA_TEXT("Player")` for a literal,
  `PANDA_STRING(name)` for a string that ends with a zero. A string comes out as a `BBString`
  (`bytes`, which end with a zero, and `length`) the caller releases:
  `bamboo_string_release(name)`.
- A list comes out as its items and their count, and the caller releases the items:
  `bamboo_list_release(found.items)`.
- A parameter that is a pointer is a place of the caller the function writes to:
  `BBInputTouch touch; if (bamboo_input_try_get_touch(0, &touch)) …`.
- `panda_log_info`, `panda_log_warning` and `panda_log_error` write the log — the Output panel
  of the editor, the console of a game — as `printf` does.
- A job of `Async` works on a worker thread and completes on the thread of the scripts:
  `bamboo_async_run(desc, work, complete)` takes a function for each. The work computes: of the
  engine it calls only what the header says may be called on any thread — the context of its
  job, `bamboo_math_…`, the log. What the two functions share is their `context`, and
  `complete.release` frees it: called once, when the job is over — after the completion, or
  without it for a job that was taken back.
- The modules of the project add their own API the same way
  (`bamboo_character_mover_api_…`, `bamboo_audio_source_component_api_…`).

A call the engine refuses does nothing and returns zero — no entity, an empty string — and the
game goes on. The log says what was refused, once for the method it happened in:
`MoveScript.update: …`. A script that has to know asks itself, right after the call:
`bamboo_error_take(NULL) != BB_ERROR_NONE`.

Everything else of the API, a script and the interface is called on one thread, the one that
calls the methods of the scripts.

## The interface

The interface of a game is views of PandaUI ([The UI of a game](ui.md)), in C through
`CPandaUI/CPandaUI.h`: types `PU<Name>`, functions `pandaui_<class>_<function>`; what is
`view.alpha = 0.5` in UIKit is `pandaui_view_set_alpha(view, 0.5f)`. A script builds the views and
gives the root one to the window:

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

- A view is held through a reference (`PULabel *`). A reference a function returns is the
  caller's, released once (`pandaui_view_release`); one passed to a function is lent for the
  call. The view lives while anything holds it — a reference, the view it is in, the window.
- A reference to a class is one to its base classes: `pandaui_as_view(title)` for a reference
  to any view (`pandaui_as_control`, `pandaui_as_panel` and the others likewise), which is
  `pandaui_label_as_view(title)` for a label. A reference to an object of a class that is not
  derived from the base does not compile.
- The other way a view is asked what it is — the cell a callback of a list is given, what a
  press found: `PULabel *label = pandaui_view_as_label(cell);` is the same reference as one to
  a label, or `NULL` when the view is no label. Nothing more is held by it and nothing is
  released.
- A callback is a function with a `context`. One the library keeps (the action of a button) may
  have a `release`, called once when the library lets the callback go — the place to free a
  context that was allocated for it. The script itself is a context that needs none, as long as
  its views are gone with it: `menuShutdown` above.
- Changes made inside `pandaui_animate` are animated:

  ```c
  static void grow(void *view) {
      pandaui_view_set_scale(view, 1.2f);
  }

  static void bounce(PUView *view) {
      PUAnimation *spring = pandaui_animation_spring(0.35f, 0.4f);
      pandaui_animate(spring, (PUScopedCallback){.context = view, .invoke = grow}, (PUCallback){0});
      pandaui_animation_release(spring);
  }
  ```

### A view of one's own

A view that draws by itself, takes the pointer or the keys itself, or says its own size is what
a class derived from `View` is in C++. In C it is a `View` made from a table of its methods,
`PUViewMethods`: every method is given the `self` the view was made with, and then the view.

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

// An entry that is left out is the method of View itself.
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

What each method is for — the drawing, the size, the subviews placed by hand, the pointer — is
said in [The UI of a game](ui.md), "A view of one's own", and the header has a word on every
entry of the table. In C:

- The view owns `self`: the function given last (`free` above) is called once, when the view
  goes. `self` keeps no reference to the view — a method is given it. A view made so is a
  `View` everywhere else: added to a view, laid out, animated; `pandaui_view_methods_self(view)`
  gives its `self` back, and `NULL` for a view that has none.
- A method that does a part of the work calls the one of its class for the rest:
  `pandaui_view_base_<method>(view, …)`, one for every entry.
- A class derived from another class than `View` — a button of one's own — is that class with
  the methods of a table over the ones it has. `pandaui_view_begin_with_methods` says that the
  next view the thread makes, by a constructor of any class, is one; the rest is as above. The
  states of a control are in the table as well:

  ```c
  // A button that sinks a little under a finger.
  static void sink(void *control) {
      pandaui_view_set_scale(control, 0.96f);
  }

  static void rise(void *control) {
      pandaui_view_set_scale(control, 1);
  }

  static void sinkingHighlighted(void *self, PUControl *control, bool highlighted) {
      (void)self;
      pandaui_control_base_set_highlighted(control, highlighted);
      const PUScopedCallback changes = {.context = control, .invoke = highlighted ? sink : rise};
      PUAnimation *quick = pandaui_animation_ease_out(0.1f);
      pandaui_animate(quick, changes, (PUCallback){0});
      pandaui_animation_release(quick);
  }

  static const PUViewMethods sinkingMethods = {.set_highlighted = sinkingHighlighted};

  static PUButton *sinkingCreate(const char *title) {
      pandaui_view_begin_with_methods(&sinkingMethods, NULL, NULL); // it needs no `self`
      return pandaui_button_create_with_title(title, strlen(title));
  }
  ```

- The size of a view with views in it starts from what they need, which is what
  `pandaui_view_base_intrinsic_content_size(view)` says. `pandaui_view_no_intrinsic_metric()` in
  a direction leaves it to them.
- `pandaui_view_get_context(view)` is the window the view is in, `NULL` while it is in none. The
  renderer of a window is the functions `pandaui_ui_renderer_…`, which take it.

What is not a script is plain C: a file of `src/` with its own header (`src/` is on the include
path), and the scripts reach each other through what such a file keeps.

## Building

`Scripts/<ProjectName>/CMakeLists.txt` of a project in C:

```cmake
cmake_minimum_required(VERSION 3.22)
project(MyGame)

find_package(PandaSDK CONFIG REQUIRED)
panda_add_scripts(MyGame LANGUAGE c)
```

Every `.c` file under `src/` is built; a file that was added is compiled by the next build. The
build needs the C compiler of the machine, the one a project in C++ is built with.

An export builds the same sources into the game ([Exporting a game](export.md)).

`.clangd` at the root of the project points a C language server at
`Scripts/<ProjectName>/cmake-build-debug`, which the first build writes; `format.sh` formats the
sources by `.clang-format`.
