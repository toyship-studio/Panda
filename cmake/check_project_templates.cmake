# Run by the packaging of the SDK:
#
#   cmake -DLANGUAGES=<PandaSDK/languages> -P check_project_templates.cmake
#
# What a project has in every language lies once, in PandaSDK/template. The languages cmake builds
# have a few files more in common: each has them in its own template (<language>/template), a change
# of one is made in all, and this script says where it was not. They are read from the template of C++.

cmake_minimum_required(VERSION 3.22)

set(first "${LANGUAGES}/cpp/template")
file(GLOB_RECURSE shared RELATIVE "${first}" "${first}/Export/native/*")
list(FILTER shared EXCLUDE REGEX "\\.DS_Store$")
foreach (script build_scripts configure_export build_export open_export)
    list(APPEND shared "Scripts/___PROJECTNAME___/scripts/${script}.sh")
endforeach ()

file(GLOB exports "${LANGUAGES}/*/template/Export/CMakeLists.txt") # a project cmake builds
set(differ "")
foreach (export IN LISTS exports)
    get_filename_component(template "${export}/../.." ABSOLUTE)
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
    message(FATAL_ERROR "The templates of the languages cmake builds share files that are the same in all, and these are not as in ${first}:\n  ${differ}")
endif ()
