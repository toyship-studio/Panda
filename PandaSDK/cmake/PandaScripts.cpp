// A part of the script library of a project written in another language than C++ (added by
// panda_target_scripts, PandaScripts.cmake). Such a library registers its classes in a function
// it defines, pandaRegisterScripts — written by the build of the project from its sources, or by
// a macro of the language. This source names the function to the engine as the library is
// loaded; the engine calls it once, when it takes the library (CBamboo/Scripts.h).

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

// A name of the outside: Xcode makes a library of the objects of the scripts, and warns of one
// that has none.
extern const bool pandaScriptsAreNamed = (Bamboo::setScriptRegistration(&registerScripts), true);
