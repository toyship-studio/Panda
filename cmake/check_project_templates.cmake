# Run by the packaging of the SDK:
#
#   cmake -DLANGUAGES=<PandaSDK/languages> -P check_project_templates.cmake
#
# The template of a language is a whole project but for its assets (<language>/template), so what
# does not depend on the language is in every one of them. These files are the same in all: a change
# of one is made in all, and this script says where it was not. They are read from the template of C++.

cmake_minimum_required(VERSION 3.22)

file(GLOB templates "${LANGUAGES}/*/template")
set(first "${LANGUAGES}/cpp/template")
set(differ "")
foreach (template IN LISTS templates)
    set(shared AGENTS.md CLAUDE.md .mcp.json)
    set(folders .claude)
    if (EXISTS "${template}/Export/CMakeLists.txt") # a project cmake builds
        list(APPEND folders Export/native)
        foreach (script build_scripts configure_export build_export open_export)
            list(APPEND shared "Scripts/___PROJECTNAME___/scripts/${script}.sh")
        endforeach ()
    endif ()
    foreach (folder IN LISTS folders)
        file(GLOB_RECURSE files RELATIVE "${first}" "${first}/${folder}/*")
        list(APPEND shared ${files})
    endforeach ()
    list(FILTER shared EXCLUDE REGEX "\\.DS_Store$")
    foreach (file IN LISTS shared)
        file(SHA256 "${first}/${file}" expected)
        set(found "")
        if (EXISTS "${template}/${file}")
            file(SHA256 "${template}/${file}" found)
        endif ()
        if (NOT found STREQUAL expected)
            list(APPEND differ "${template}/${file}")
        endif ()
    endforeach ()
endforeach ()

if (differ)
    list(JOIN differ "\n  " differ)
    message(FATAL_ERROR "The templates of the languages share files that are the same in all, and these are not as in ${first}:\n  ${differ}")
endif ()
