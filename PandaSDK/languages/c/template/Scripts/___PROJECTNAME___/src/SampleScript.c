#include <PandaScript.h>

// A script: the entity it is on, then what it keeps.
typedef struct SampleScript {
    BBEntityHandle entity;
    int32_t value;
} SampleScript;

static void sampleScriptUpdate(void *instance, float deltaTime) {
    SampleScript *self = instance;
    (void)deltaTime;
    if (bamboo_input_is_key_pressed(BB_KEY_L)) {
        panda_log_info("Hello Panda! value: %d", self->value);
    }
}

PANDA_SCRIPT(SampleScript) {
    PANDA_FIELD(value, INTEGER);
    script->methods.update = sampleScriptUpdate;
}
