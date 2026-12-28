// The functions of the module are in a library of the PandaSDK, and so is what nothing of the scripts
// names: the entry of the script library, and the source that calls the function the scripts are
// registered in (ScriptLibrary.cpp). They are named here, so that the linker takes them.
extern const void *pandaLoadScriptBundle(const void *);
extern const _Bool pandaScriptsAreNamed;

__attribute__((used)) static const void *const entry = (const void *)&pandaLoadScriptBundle;
__attribute__((used)) static const _Bool *const names = &pandaScriptsAreNamed;
