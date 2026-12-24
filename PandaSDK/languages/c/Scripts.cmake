# Run by the build of a project written in C (language.cmake): writes the source that tells the
# engine of the script classes of the project.
#
#   cmake -DSOURCES=<a file that lists the sources, one a line> -DOUTPUT=<Scripts.c> -P Scripts.cmake
#
# A script is a PANDA_SCRIPT(Name) of the sources (PandaScript.h). The sources are read as text —
# a class is found by its macro, wherever it stands in a file.

# A script run by itself has the policies of no version until it names one (CMake before 4
# reads `IN_LIST` as a word then).
cmake_minimum_required(VERSION 3.22)

file(STRINGS "${SOURCES}" sources)
set(scripts "")
foreach (source IN LISTS sources)
    file(READ "${source}" text)
    # What a comment says is no class.
    string(REGEX REPLACE "/\\*([^*]|\\*+[^*/])*\\*+/" "" text "${text}")
    string(REGEX REPLACE "//[^\n]*" "" text "${text}")
    string(REGEX MATCHALL "(^|[^A-Za-z0-9_])PANDA_SCRIPT[ \t\r\n]*\\([ \t\r\n]*[A-Za-z_][A-Za-z0-9_]*[ \t\r\n]*\\)" uses "${text}")
    foreach (use IN LISTS uses)
        string(REGEX REPLACE "^.*\\([ \t\r\n]*([A-Za-z_][A-Za-z0-9_]*)[ \t\r\n]*\\)$" "\\1" script "${use}")
        # `#define PANDA_SCRIPT(Type)` of a header that wraps the macro names no class.
        if (NOT script IN_LIST scripts)
            list(APPEND scripts "${script}")
        endif ()
    endforeach ()
endforeach ()
list(SORT scripts)

set(text "// Written by the build of the project (languages/c of the PandaSDK): the script classes of its\n")
string(APPEND text "// sources, told to the engine when it takes the library. Not edited by hand.\n\n")
foreach (script IN LISTS scripts)
    string(APPEND text "void pandaScript_${script}(void);\n")
endforeach ()
string(APPEND text "\nvoid pandaRegisterScripts(void);\n")
string(APPEND text "void pandaRegisterScripts(void) {\n")
foreach (script IN LISTS scripts)
    string(APPEND text "    pandaScript_${script}();\n")
endforeach ()
string(APPEND text "}\n")
file(WRITE "${OUTPUT}" "${text}")
