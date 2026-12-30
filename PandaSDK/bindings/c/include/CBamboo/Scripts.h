// The scripts of a game written in another language than C++: how the library is told of their
// classes. A class is its name, the fields it publishes and a table of functions: the library
// makes an instance for an entity that has the script, writes the fields the world holds for it,
// and calls the methods of BBScriptMethods (CBamboo.h) with the instance. What a field and a
// class are is said once, for every language, in docs/reference/scripts.md and fields.md.
//
// A language writes this table from what its own classes say (a module of Swift, a crate of
// Rust, the macros of PandaScript.h for C). A library of scripts registers its classes in one
// function it defines, `void pandaRegisterScripts(void)`: the SDK calls it once, when the engine
// takes the library — after everything the library runs at load has run, on the main thread.

#ifndef CBAMBOO_SCRIPTS_H
#define CBAMBOO_SCRIPTS_H

#include "CBamboo.h"

#ifdef __cplusplus
extern "C" {
#endif

// What one value of a field is. The numbers are written into world files.
typedef int32_t BBScriptFieldType;
#define BB_SCRIPT_FIELD_INTEGER ((BBScriptFieldType)0)  // an int32
#define BB_SCRIPT_FIELD_FLOAT ((BBScriptFieldType)1)    // a float
#define BB_SCRIPT_FIELD_ENTITY ((BBScriptFieldType)2)   // a BBEntityHandle
#define BB_SCRIPT_FIELD_TEXTURE ((BBScriptFieldType)3)  // a BBTextureHandle
#define BB_SCRIPT_FIELD_MATERIAL ((BBScriptFieldType)4) // a BBMaterialHandle
#define BB_SCRIPT_FIELD_WORLD ((BBScriptFieldType)5)    // a BBWorldHandle
#define BB_SCRIPT_FIELD_FONT ((BBScriptFieldType)6)     // a BBFontHandle
#define BB_SCRIPT_FIELD_MESH ((BBScriptFieldType)7)     // a BBMeshHandle
#define BB_SCRIPT_FIELD_ASSET ((BBScriptFieldType)8)    // a handle of the kind `kind` names

// A field a class publishes: shown in the inspector, kept in the world, written into the
// instance before its `start`. The world is the only source of its value: a field the world
// does not list is written as zero.
typedef struct BBScriptField {
    const char *name;       // as the inspector shows it and the world names it; ends with a zero
    BBScriptFieldType type; // what one value is
    bool list;              // any number of values, in their order
    const char *kind;       // of an ASSET field: the kind of its assets ("audio"); null otherwise
} BBScriptField;

typedef struct BBScriptClass {
    const char *name; // as worlds name it; ends with a zero
    int32_t order;    // the classes of a lower order are updated first
    const BBScriptField *fields;
    size_t field_count;
    // Given to `create`.
    void *context;
    // An instance of the class for an entity: what the functions below and the methods are
    // called with as `self`. Null — no instance, and the entity is left without the script.
    void *(*create)(void *context, BBEntityHandle entity);
    // The instance is no more. Called once, after its `shutdown`.
    void (*destroy)(void *self);
    // The values the world holds for the field `field` — its index in `fields`: `count` items
    // of 4 bytes each, an int32, a float or the number of a handle. A field that is no list is
    // given one value.
    void (*assign)(void *self, uint32_t field, const void *values, uint32_t count);
    BBScriptMethods methods;
} BBScriptClass;

// Tells the library of a class. The names and the fields are copied; `context` and the
// functions are used as long as the library of the scripts is loaded. A class of a name that is
// registered already is left as it was.
BAMBOO_C_API void bamboo_script_class_register(const BBScriptClass *script_class);

// The scripts of an entity, one at a time: the `self` of the script at `index` — what `create`
// of its class returned — and null past the last one. They stand in no order a caller may count
// on, and in the same one until the entity gets a script or loses one. This is how a language
// finds the script of a class on another entity (EntityAPI::getScript of C++): its own instances
// say what class they are of.
BAMBOO_C_API void *bamboo_script_at(BBEntityHandle entity, size_t index);

// The size of BBScriptClass in this library. A language that cannot read this header declares
// the structures of it again (the crate of Rust: bindings/rust/crate/src/script.rs — a change
// made here is made there too) and checks, before it registers a class, that its table is the
// one of the library.
BAMBOO_C_API size_t bamboo_script_class_size(void);

#ifdef __cplusplus
}
#endif

#endif
