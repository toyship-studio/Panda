// A part of the scripts of a project written in another language than C++. They register their
// classes in a function they define, pandaRegisterScripts — written by the build of the project
// from its sources, or by a macro of the language. This source names the function to the engine as
// the scripts are loaded; the engine calls it once, when it takes them (CBamboo/Scripts.h).
//
// Nothing of the scripts names this source, so what links them asks for `pandaScriptsAreNamed`:
// ScriptsLink.cpp of the SDK where cmake builds a project, the module CBamboo of the Swift package.

#include <Bamboo/ScriptRegistry/ScriptRegistry.hpp>

#if defined(_WIN32)
#    ifndef WIN32_LEAN_AND_MEAN
#        define WIN32_LEAN_AND_MEAN
#    endif
#    ifndef NOMINMAX
#        define NOMINMAX
#    endif
#    include <windows.h>
#endif

extern "C" void pandaRegisterScripts(void);

namespace {

void registerScripts() {
#if defined(_WIN32)
    // The library stays in the process when the engine lets it go (why — PandaScripts.cmake, where
    // the linker of the other systems is told so).
    HMODULE self = nullptr;
    GetModuleHandleExW(
        GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
        reinterpret_cast<LPCWSTR>(&registerScripts),
        &self
    );
#endif
    pandaRegisterScripts();
}

} // namespace

extern "C" {
extern const bool pandaScriptsAreNamed;
const bool pandaScriptsAreNamed = (Bamboo::setScriptRegistration(&registerScripts), true);
}
