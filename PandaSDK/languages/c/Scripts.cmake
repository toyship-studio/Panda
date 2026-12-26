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

# What a string or a comment says is no class. They are looked for at once, and the one that begins
# first counts: the `/*` of "Levels/*" opens no comment, and a quote in a comment opens no string.
# The expressions take plain text by the run and not by the letter: a group repeated for every
# letter runs CMake out of its stack at a long comment.
set(string "\"[^\"\\\\\n]*(\\\\.[^\"\\\\\n]*)*\"")
set(character "'[^'\\\\\n]*(\\\\.[^'\\\\\n]*)*'")
set(comment "/\\*[^*]*\\*+([^*/][^*]*\\*+)*/")

# Without the encoding CMake reads ASCII, and a path with other letters falls to pieces.
file(STRINGS "${SOURCES}" sources ENCODING UTF-8)
set(scripts "")
foreach (source IN LISTS sources)
    file(READ "${source}" text)
    # A line that ends with a backslash goes on in the next one, a comment of `//` too.
    string(REGEX REPLACE "\\\\\r?\n" "" text "${text}")
    string(REGEX REPLACE "${string}|${character}|//[^\n]*|${comment}" " " text "${text}")
    string(REGEX MATCHALL "(^|[^A-Za-z0-9_])PANDA_SCRIPT[ \t\r\n]*\\([ \t\r\n]*[A-Za-z_][A-Za-z0-9_]*[ \t\r\n]*\\)" uses "${text}")
    foreach (use IN LISTS uses)
        string(REGEX REPLACE "^.*\\([ \t\r\n]*([A-Za-z_][A-Za-z0-9_]*)[ \t\r\n]*\\)$" "\\1" script "${use}")
        # A class both sides of an `#if` describe is one.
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
