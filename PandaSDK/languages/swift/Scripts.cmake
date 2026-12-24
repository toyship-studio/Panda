# Run by the build of a project written in Swift (language.cmake): writes the source that tells
# the engine of the script classes of the project.
#
#   cmake -DSOURCES=<a file that lists the sources, one a line> -DOUTPUT=<Scripts.swift> -P Scripts.cmake
#
# A script is a class of the sources that derives from Script, or from a class that is one:
# `final class Rotator: Script`. The sources are read as text — a class is found by its
# declaration, wherever it stands in a file.

# A script run by itself has the policies of no version until it names one (CMake before 4
# reads `IN_LIST` as a word then).
cmake_minimum_required(VERSION 3.22)

file(STRINGS "${SOURCES}" sources)
set(classes "")
foreach (source IN LISTS sources)
    file(READ "${source}" text)
    # What a comment says is no declaration.
    string(REGEX REPLACE "/\\*([^*]|\\*+[^*/])*\\*+/" "" text "${text}")
    string(REGEX REPLACE "//[^\n]*" "" text "${text}")
    string(REGEX MATCHALL
        "(^|[^A-Za-z0-9_])class[ \t\r\n]+[A-Za-z_][A-Za-z0-9_]*[ \t\r\n]*:[ \t\r\n]*[A-Za-z_][A-Za-z0-9_.]*"
        declarations "${text}")
    foreach (declaration IN LISTS declarations)
        string(REGEX REPLACE
            "^.*class[ \t\r\n]+([A-Za-z_][A-Za-z0-9_]*)[ \t\r\n]*:[ \t\r\n]*([A-Za-z_][A-Za-z0-9_.]*)$" "\\1=\\2"
            class "${declaration}")
        list(APPEND classes "${class}")
    endforeach ()
endforeach ()

# From Script down: a class is a script when its base is one.
set(scripts "")
set(bases Script Bamboo.Script)
while (bases)
    set(found "")
    foreach (class IN LISTS classes)
        string(REGEX REPLACE "=.*$" "" name "${class}")
        string(REGEX REPLACE "^.*=" "" base "${class}")
        if (base IN_LIST bases AND NOT name IN_LIST scripts)
            list(APPEND scripts "${name}")
            list(APPEND found "${name}")
        endif ()
    endforeach ()
    set(bases ${found})
endwhile ()
list(SORT scripts)

set(text "// Written by the build of the project (languages/swift of the PandaSDK): the script classes of its\n")
string(APPEND text "// sources, told to the engine when it takes the library. Not edited by hand.\n\n")
string(APPEND text "import Bamboo\n\n")
string(APPEND text "@_cdecl(\"pandaRegisterScripts\")\n")
string(APPEND text "public func _pandaRegisterScripts() {\n")
string(APPEND text "    MainActor.assumeIsolated {\n")
foreach (script IN LISTS scripts)
    string(APPEND text "        Script.register(${script}.self)\n")
endforeach ()
string(APPEND text "    }\n")
string(APPEND text "}\n")
file(WRITE "${OUTPUT}" "${text}")
