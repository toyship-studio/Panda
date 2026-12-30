// The scripts of a game written in C: how a script and its fields are described — what
// Bamboo::Script, PANDA_FIELD and REGISTER_SCRIPT are for a project in C++ (docs/reference/scripts.md
// and fields.md say what a script and a field are; that holds here word for word).
//
//     #include <PandaScript.h>
//
//     typedef struct Rotator {
//         BBEntityHandle entity; // the entity the script is on: always the first member
//         float speed;
//         BBEntityHandle target;
//         PANDA_LIST(BBTextureHandle) frames;
//     } Rotator;
//
//     static void rotatorUpdate(void *instance, float deltaTime) {
//         Rotator *self = instance;
//         BBVec3 turn = {0, self->speed * deltaTime, 0};
//         bamboo_transform_component_api_rotate_euler(self->entity, turn);
//     }
//
//     PANDA_SCRIPT(Rotator) {
//         PANDA_FIELD(speed, FLOAT);
//         PANDA_FIELD(target, ENTITY);
//         PANDA_LIST_FIELD(frames, TEXTURE);
//         script->methods.update = rotatorUpdate;
//     }
//
// A script is a structure: the engine makes one, zeroed, for an entity that has the script,
// writes `entity` and the fields the world holds, and calls the methods the class named with
// it. The game API is CBamboo/CBamboo.h and the interface is CPandaUI/CPandaUI.h: both are
// included here. A PANDA_SCRIPT of the sources of a project is a script of the project: the
// build lists them (languages/c of the SDK) and the engine learns of them when it takes the
// library.

#ifndef PANDA_SCRIPT_H
#define PANDA_SCRIPT_H

#include <CBamboo/CBamboo.h>
#include <CBamboo/Scripts.h>
#include <CPandaUI/CPandaUI.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// What a class tells of itself in the body of PANDA_SCRIPT, as `script`.
typedef struct PandaScriptClass {
    // The methods of the class, each called with the script as `instance`: the frame calls
    // fixed_update before every physics step, then update and late_update (CBamboo.h says when
    // each is called). A method left null is not called.
    BBScriptMethods methods;
    // The scripts of a lower order are called first.
    int32_t order;
    // For the macros below.
    void *fields;
} PandaScriptClass;

// What the body of PANDA_SCRIPT is given and need not use: a script without fields names none
// through `self`.
#if defined(__GNUC__)
#    define PANDA_MAYBE_UNUSED __attribute__((unused))
#else
#    define PANDA_MAYBE_UNUSED
#endif

// The class `Type`: a structure whose first member is `BBEntityHandle entity`. What follows is
// the body of a function that is given `script` — its fields are named there with the macros
// below, its methods and its order are set.
#define PANDA_SCRIPT(Type)                                                                                             \
    _Static_assert(                                                                                                    \
        offsetof(Type, entity) == 0 && sizeof(((Type *)0)->entity) == sizeof(BBEntityHandle),                          \
        #Type ": the first member of a script is `BBEntityHandle entity`"                                              \
    );                                                                                                                 \
    static void Type##_describe(PandaScriptClass *script, Type *self);                                                 \
    static void Type##_describeScript(PandaScriptClass *script, void *self) {                                          \
        Type##_describe(script, (Type *)self);                                                                         \
    }                                                                                                                  \
    void pandaScript_##Type(void);                                                                                     \
    void pandaScript_##Type(void) {                                                                                    \
        panda_script_register(#Type, sizeof(Type), Type##_describeScript);                                             \
    }                                                                                                                  \
    static void Type##_describe(PANDA_MAYBE_UNUSED PandaScriptClass *script, PANDA_MAYBE_UNUSED Type *self)

// A field of the script: a member the inspector shows and a world keeps. The kind says what the
// member holds — INTEGER (an int32_t), FLOAT (a float), ENTITY, TEXTURE, MATERIAL, WORLD, FONT,
// MESH (the handle of that name: BBEntityHandle, BBTextureHandle, …). The world is the only
// source of the value: the engine writes it before `start`, and a field the world does not list
// is written as zero.
#define PANDA_FIELD(member, KIND)                                                                                      \
    do {                                                                                                               \
        _Static_assert(PANDA_FIELD_HOLDS_##KIND(self->member), #member ": the member is not what a " #KIND " field holds"); \
        panda_script_field(script, #member, BB_SCRIPT_FIELD_##KIND, NULL, PANDA_MEMBER_OFFSET(member));                \
    } while (0)

// A field that names an asset of a kind a module brings: the member is the handle of the kind
// and `kind` its constant — PANDA_ASSET_FIELD(clip, BB_AUDIO_CLIP_HANDLE_ASSET_KIND).
#define PANDA_ASSET_FIELD(member, kind)                                                                                \
    do {                                                                                                               \
        _Static_assert(PANDA_FIELD_HOLDS_ASSET(self->member), #member ": the member is not a handle");                 \
        panda_script_field(script, #member, BB_SCRIPT_FIELD_ASSET, kind, PANDA_MEMBER_OFFSET(member));                 \
    } while (0)

// A member that holds any number of values, in their order: `PANDA_LIST(BBTextureHandle) frames`.
// The items are the engine's: it replaces them when the world writes the field and releases
// them with the script.
#define PANDA_LIST(Type)                                                                                               \
    struct {                                                                                                           \
        Type *items;                                                                                                   \
        size_t count;                                                                                                  \
    }

// A field that is a list: the member is a PANDA_LIST of what the kind holds.
#define PANDA_LIST_FIELD(member, KIND)                                                                                 \
    do {                                                                                                               \
        _Static_assert(                                                                                                \
            PANDA_FIELD_HOLDS_##KIND(*self->member.items), #member ": the member is not a list of what a " #KIND " field holds" \
        );                                                                                                             \
        panda_script_list_field(                                                                                       \
            script, #member, BB_SCRIPT_FIELD_##KIND, NULL, PANDA_MEMBER_OFFSET(member.items), PANDA_MEMBER_OFFSET(member.count) \
        );                                                                                                             \
    } while (0)

#define PANDA_ASSET_LIST_FIELD(member, kind)                                                                           \
    do {                                                                                                               \
        _Static_assert(PANDA_FIELD_HOLDS_ASSET(*self->member.items), #member ": the member is not a list of handles"); \
        panda_script_list_field(                                                                                       \
            script, #member, BB_SCRIPT_FIELD_ASSET, kind, PANDA_MEMBER_OFFSET(member.items), PANDA_MEMBER_OFFSET(member.count) \
        );                                                                                                             \
    } while (0)

// The script of the class `Type` on an entity, and NULL when the entity has none — what
// EntityAPI::getScript<Type> is in C++:
//
//     Coin *coin = PANDA_GET_SCRIPT(sensor, Coin);
//     if (coin != NULL) { coinTake(coin); }
//
// The structure of the class is declared where both sources see it, in a header of the project.
// The script ends with its entity: ask again rather than keep the pointer.
#define PANDA_GET_SCRIPT(entity, Type) ((Type *)panda_script_get((entity), #Type))

// A string for a function of the game API or of the interface, which takes the bytes and their
// count: PANDA_TEXT("Player") for a literal, PANDA_STRING(name) for a string that ends with a zero.
#define PANDA_TEXT(literal) ("" literal), (sizeof(literal) - 1)
#define PANDA_STRING(string) (string), strlen(string)

#if defined(__GNUC__)
#    define PANDA_PRINTF(text, values) __attribute__((format(printf, text, values)))
#else
#    define PANDA_PRINTF(text, values)
#endif

#ifdef __cplusplus
extern "C" {
#endif

// A line of the log — the Output panel of the editor, the console of a game — written as
// printf writes it.
void panda_log_info(const char *format, ...) PANDA_PRINTF(1, 2);
void panda_log_warning(const char *format, ...) PANDA_PRINTF(1, 2);
void panda_log_error(const char *format, ...) PANDA_PRINTF(1, 2);

// What the macros above are written with.
void *panda_script_get(BBEntityHandle entity, const char *name);
void panda_script_register(const char *name, size_t size, void (*describe)(PandaScriptClass *script, void *self));
void panda_script_field(PandaScriptClass *script, const char *name, BBScriptFieldType type, const char *kind, size_t offset);
void panda_script_list_field(
    PandaScriptClass *script, const char *name, BBScriptFieldType type, const char *kind, size_t items_offset, size_t count_offset
);

#ifdef __cplusplus
}
#endif

#define PANDA_MEMBER_OFFSET(member) ((size_t)((const char *)&self->member - (const char *)self))
#define PANDA_FIELD_HOLDS_INTEGER(value) _Generic((value), int32_t: 1, default: 0)
#define PANDA_FIELD_HOLDS_FLOAT(value) _Generic((value), float: 1, default: 0)
#define PANDA_FIELD_HOLDS_ENTITY(value) _Generic((value), uint32_t: 1, default: 0)
#define PANDA_FIELD_HOLDS_TEXTURE(value) _Generic((value), uint32_t: 1, default: 0)
#define PANDA_FIELD_HOLDS_MATERIAL(value) _Generic((value), uint32_t: 1, default: 0)
#define PANDA_FIELD_HOLDS_WORLD(value) _Generic((value), uint32_t: 1, default: 0)
#define PANDA_FIELD_HOLDS_FONT(value) _Generic((value), uint32_t: 1, default: 0)
#define PANDA_FIELD_HOLDS_MESH(value) _Generic((value), uint32_t: 1, default: 0)
#define PANDA_FIELD_HOLDS_ASSET(value) _Generic((value), uint32_t: 1, default: 0)

#endif
