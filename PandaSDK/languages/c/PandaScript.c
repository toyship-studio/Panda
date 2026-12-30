// The scripts of a game written in C (include/PandaScript.h): compiled into the script library
// of every project in C. A class of PANDA_SCRIPT becomes a class of the engine here
// (CBamboo/Scripts.h): its instances are made and released, the fields the world holds are
// written into them, and a call of the game API that failed inside a method is said in the log.

#include "PandaScript.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

// A field of a class: where in the structure its value is.
typedef struct PandaScriptFieldPlace {
    bool list;
    size_t offset;       // of the value, or of the `items` of a list
    size_t count_offset; // of the `count` of a list
} PandaScriptFieldPlace;

// What a class keeps as long as the library is loaded.
typedef struct PandaScriptType {
    const char *name;
    size_t size;
    BBScriptMethods methods;
    BBScriptField *fields;
    PandaScriptFieldPlace *places;
    size_t field_count;
    bool failed; // a field could not be kept: the class is not registered
} PandaScriptType;

// An instance: what the engine holds as `self`. The structure of the script follows it.
typedef struct PandaScriptInstance {
    const PandaScriptType *type;
} PandaScriptInstance;

// The header takes the room of the strictest alignment malloc gives on the platforms of the
// engine, so the structure after it stands as one that malloc returned.
#define PANDA_SCRIPT_HEADER_SIZE ((size_t)16)
_Static_assert(sizeof(PandaScriptInstance) <= PANDA_SCRIPT_HEADER_SIZE, "the header of an instance has its room");

static void *panda_script_of(void *self) {
    return (char *)self + PANDA_SCRIPT_HEADER_SIZE;
}

/* ------------------------------ The log ------------------------------ */

static void panda_log(BBLoggerMessageType type, const char *format, va_list arguments) {
    char line[1024];
    va_list measured;
    va_copy(measured, arguments);
    const int length = vsnprintf(line, sizeof(line), format, measured);
    va_end(measured);
    if (length < 0) {
        return;
    }
    if ((size_t)length < sizeof(line)) {
        bamboo_logger_log(type, line, (size_t)length);
        return;
    }
    char *whole = malloc((size_t)length + 1);
    if (whole == NULL) {
        bamboo_logger_log(type, line, sizeof(line) - 1);
        return;
    }
    vsnprintf(whole, (size_t)length + 1, format, arguments);
    bamboo_logger_log(type, whole, (size_t)length);
    free(whole);
}

void panda_log_info(const char *format, ...) {
    va_list arguments;
    va_start(arguments, format);
    panda_log(BB_LOGGER_MESSAGE_TYPE_INFO, format, arguments);
    va_end(arguments);
}

void panda_log_warning(const char *format, ...) {
    va_list arguments;
    va_start(arguments, format);
    panda_log(BB_LOGGER_MESSAGE_TYPE_WARNING, format, arguments);
    va_end(arguments);
}

void panda_log_error(const char *format, ...) {
    va_list arguments;
    va_start(arguments, format);
    panda_log(BB_LOGGER_MESSAGE_TYPE_ERROR, format, arguments);
    va_end(arguments);
}

// A call of the game API or of the interface that fails returns zero and keeps why
// (bamboo_error_take). A script in C rarely asks: what a method left behind is said here, once
// for the call of the method.
static void panda_script_report(const PandaScriptType *type, const char *method) {
    BBString message = {NULL, 0};
    if (bamboo_error_take(&message) != BB_ERROR_NONE) {
        panda_log_error("%s.%s: %s", type->name, method, message.bytes != NULL ? message.bytes : "a call of the game API failed");
    }
    bamboo_string_release(message);
    PUString text = {NULL, 0};
    if (pandaui_error_take(&text) != PU_ERROR_NONE) {
        panda_log_error("%s.%s: %s", type->name, method, text.bytes != NULL ? text.bytes : "a call of the interface failed");
    }
    pandaui_string_release(text);
}

/* ------------------------------ The methods ------------------------------ */

// The engine calls these with the instance; each calls the method of the class with the
// structure of the script. One is given to the engine only where the class has the method.

static const PandaScriptType *panda_script_type(void *self) {
    return ((PandaScriptInstance *)self)->type;
}

static void panda_script_start(void *self) {
    panda_script_type(self)->methods.start(panda_script_of(self));
    panda_script_report(panda_script_type(self), "start");
}

static void panda_script_fixed_update(void *self, float step_time) {
    panda_script_type(self)->methods.fixed_update(panda_script_of(self), step_time);
    panda_script_report(panda_script_type(self), "fixed_update");
}

static void panda_script_update(void *self, float delta_time) {
    panda_script_type(self)->methods.update(panda_script_of(self), delta_time);
    panda_script_report(panda_script_type(self), "update");
}

static void panda_script_late_update(void *self, float delta_time) {
    panda_script_type(self)->methods.late_update(panda_script_of(self), delta_time);
    panda_script_report(panda_script_type(self), "late_update");
}

static void panda_script_begin_collision_touch(void *self, BBEntityHandle other) {
    panda_script_type(self)->methods.begin_collision_touch(panda_script_of(self), other);
    panda_script_report(panda_script_type(self), "begin_collision_touch");
}

static void panda_script_end_collision_touch(void *self, BBEntityHandle other) {
    panda_script_type(self)->methods.end_collision_touch(panda_script_of(self), other);
    panda_script_report(panda_script_type(self), "end_collision_touch");
}

static void panda_script_begin_sensor_overlap(void *self, BBEntityHandle sensor) {
    panda_script_type(self)->methods.begin_sensor_overlap(panda_script_of(self), sensor);
    panda_script_report(panda_script_type(self), "begin_sensor_overlap");
}

static void panda_script_end_sensor_overlap(void *self, BBEntityHandle sensor) {
    panda_script_type(self)->methods.end_sensor_overlap(panda_script_of(self), sensor);
    panda_script_report(panda_script_type(self), "end_sensor_overlap");
}

static void panda_script_on_application_focus(void *self, bool focused) {
    panda_script_type(self)->methods.on_application_focus(panda_script_of(self), focused);
    panda_script_report(panda_script_type(self), "on_application_focus");
}

static void panda_script_on_application_pause(void *self, bool paused) {
    panda_script_type(self)->methods.on_application_pause(panda_script_of(self), paused);
    panda_script_report(panda_script_type(self), "on_application_pause");
}

static void panda_script_shutdown(void *self) {
    panda_script_type(self)->methods.shutdown(panda_script_of(self));
    panda_script_report(panda_script_type(self), "shutdown");
}

/* ------------------------------ The script of another entity ------------------------------ */

// The scripts of a project are of this source: each says its class, and the name of a class is
// one in a project (two PANDA_SCRIPT of a name do not link).
void *panda_script_get(BBEntityHandle entity, const char *name) {
    for (size_t index = 0;; index++) {
        void *self = bamboo_script_at(entity, index);
        if (self == NULL) {
            return NULL;
        }
        if (strcmp(panda_script_type(self)->name, name) == 0) {
            return panda_script_of(self);
        }
    }
}

/* ------------------------------ The instances ------------------------------ */

static void *panda_script_create(void *context, BBEntityHandle entity) {
    const PandaScriptType *type = context;
    PandaScriptInstance *instance = calloc(1, PANDA_SCRIPT_HEADER_SIZE + type->size);
    if (instance == NULL) {
        return NULL;
    }
    instance->type = type;
    // The first member of a script is its entity (PANDA_SCRIPT holds that).
    memcpy(panda_script_of(instance), &entity, sizeof(entity));
    return instance;
}

// The items of a list field of a script, and their count, are members of its structure: read
// and written as bytes, whatever the type of the items is.
static void panda_script_set_list(char *script, const PandaScriptFieldPlace *place, void *items, size_t count) {
    void *previous = NULL;
    memcpy(&previous, script + place->offset, sizeof(previous));
    free(previous);
    memcpy(script + place->offset, &items, sizeof(items));
    memcpy(script + place->count_offset, &count, sizeof(count));
}

static void panda_script_destroy(void *self) {
    const PandaScriptType *type = panda_script_type(self);
    for (size_t index = 0; index < type->field_count; index++) {
        if (type->places[index].list) {
            panda_script_set_list(panda_script_of(self), &type->places[index], NULL, 0);
        }
    }
    free(self);
}

// A value of a field crosses as four bytes: an int32, a float or the number of a handle.
#define PANDA_SCRIPT_FIELD_ITEM_SIZE 4

static void panda_script_assign(void *self, uint32_t field, const void *values, uint32_t count) {
    const PandaScriptType *type = panda_script_type(self);
    if (field >= type->field_count) {
        return;
    }
    const PandaScriptFieldPlace *place = &type->places[field];
    char *script = panda_script_of(self);
    if (!place->list) {
        if (values != NULL && count > 0) {
            memcpy(script + place->offset, values, PANDA_SCRIPT_FIELD_ITEM_SIZE);
        }
        return;
    }
    if (values == NULL || count == 0) {
        panda_script_set_list(script, place, NULL, 0);
        return;
    }
    void *items = malloc((size_t)count * PANDA_SCRIPT_FIELD_ITEM_SIZE);
    if (items == NULL) {
        panda_log_error("%s: no memory for the %u items of the field %s", type->name, (unsigned)count, type->fields[field].name);
        return;
    }
    memcpy(items, values, (size_t)count * PANDA_SCRIPT_FIELD_ITEM_SIZE);
    panda_script_set_list(script, place, items, count);
}

/* ------------------------------ The classes ------------------------------ */

static void panda_script_add_field(
    PandaScriptClass *script, const char *name, BBScriptFieldType type, const char *kind, PandaScriptFieldPlace place
) {
    PandaScriptType *described = script->fields;
    if (described->failed) {
        return;
    }
    const size_t count = described->field_count + 1;
    BBScriptField *fields = realloc(described->fields, count * sizeof(*fields));
    if (fields != NULL) {
        described->fields = fields;
    }
    PandaScriptFieldPlace *places = realloc(described->places, count * sizeof(*places));
    if (places != NULL) {
        described->places = places;
    }
    if (fields == NULL || places == NULL) {
        described->failed = true;
        return;
    }
    // The names are literals of the macros: they live as long as the library does.
    fields[count - 1] = (BBScriptField){.name = name, .type = type, .list = place.list, .kind = kind};
    places[count - 1] = place;
    described->field_count = count;
}

void panda_script_field(PandaScriptClass *script, const char *name, BBScriptFieldType type, const char *kind, size_t offset) {
    panda_script_add_field(script, name, type, kind, (PandaScriptFieldPlace){.list = false, .offset = offset, .count_offset = 0});
}

void panda_script_list_field(
    PandaScriptClass *script, const char *name, BBScriptFieldType type, const char *kind, size_t items_offset, size_t count_offset
) {
    panda_script_add_field(
        script, name, type, kind, (PandaScriptFieldPlace){.list = true, .offset = items_offset, .count_offset = count_offset}
    );
}

void panda_script_register(const char *name, size_t size, void (*describe)(PandaScriptClass *script, void *self)) {
    // The class is kept as long as the library is loaded: the engine holds it as the context
    // of its instances.
    PandaScriptType *type = calloc(1, sizeof(*type));
    // A structure that is never on an entity: the macros of the fields measure where its members are.
    void *measured = calloc(1, size);
    if (type == NULL || measured == NULL) {
        free(type);
        free(measured);
        panda_log_error("%s: no memory to register the script", name);
        return;
    }
    type->name = name;
    type->size = size;
    PandaScriptClass script = {.order = 0, .fields = type};
    describe(&script, measured);
    free(measured);
    if (type->failed) {
        panda_log_error("%s: no memory to register the script", name);
        free(type->fields);
        free(type->places);
        free(type);
        return;
    }
    type->methods = script.methods;
    const BBScriptMethods *methods = &type->methods;
    const BBScriptClass described = {
        .name = name,
        .order = script.order,
        .fields = type->fields,
        .field_count = type->field_count,
        .context = type,
        .create = panda_script_create,
        .destroy = panda_script_destroy,
        .assign = panda_script_assign,
        .methods =
            {
                .start = methods->start != NULL ? panda_script_start : NULL,
                .fixed_update = methods->fixed_update != NULL ? panda_script_fixed_update : NULL,
                .update = methods->update != NULL ? panda_script_update : NULL,
                .late_update = methods->late_update != NULL ? panda_script_late_update : NULL,
                .begin_collision_touch = methods->begin_collision_touch != NULL ? panda_script_begin_collision_touch : NULL,
                .end_collision_touch = methods->end_collision_touch != NULL ? panda_script_end_collision_touch : NULL,
                .begin_sensor_overlap = methods->begin_sensor_overlap != NULL ? panda_script_begin_sensor_overlap : NULL,
                .end_sensor_overlap = methods->end_sensor_overlap != NULL ? panda_script_end_sensor_overlap : NULL,
                .on_application_focus = methods->on_application_focus != NULL ? panda_script_on_application_focus : NULL,
                .on_application_pause = methods->on_application_pause != NULL ? panda_script_on_application_pause : NULL,
                .shutdown = methods->shutdown != NULL ? panda_script_shutdown : NULL,
            },
    };
    bamboo_script_class_register(&described);
    panda_script_report(type, "register");
}
