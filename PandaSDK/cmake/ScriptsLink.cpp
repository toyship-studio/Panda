// A part of the scripts of a project written in another language than C++ (PandaScripts.cmake).
//
// The engine calls the function the scripts register their classes in, `pandaRegisterScripts`, from
// a source of its library that nothing of the scripts names. It is named here, so that the linker
// takes it, and the function with it: the tool of a language may have put that into a library too.
// The source is in C++, so the scripts are linked by the C++ compiler, as the engine is.

extern "C" {
void pandaRegisterScripts(void);
extern const bool pandaScriptsAreNamed;
}

struct PandaScriptsLink {
    void (*scripts)(void);
    const bool *engine;
};

extern const PandaScriptsLink pandaScriptsLink;
const PandaScriptsLink pandaScriptsLink = {&pandaRegisterScripts, &pandaScriptsAreNamed};
