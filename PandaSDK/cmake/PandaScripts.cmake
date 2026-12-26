# The scripts of a project (context/bindings.md of the engine). A project is written in one
# language — the `"language"` of its .Panda/project.json — and its scripts lie in Scripts/<Name>/,
# as that language lays a project out.
#
#   panda_add_scripts(<target> LANGUAGE <language> [DIRECTORY <dir>])
#       the script library of the project: what the editor builds and loads. <dir> is the folder
#       of the scripts; the folder of the CMakeLists.txt unless given.
#
#   panda_target_scripts(<target> LANGUAGE <language> DIRECTORY <dir>)
#       the same scripts as a part of <target> — the game an export builds, which links them
#       into its executable (Export/CMakeLists.txt of a project).
#
# A language is a folder of the package (<sdk>/languages/<language>): its language.cmake says how
# its sources become a part of a target. C++ is one of them, and the one every package has.
# Nothing of a language is looked for until a project asks for it here: a project in C++ never
# meets the tools of another one.

include_guard(GLOBAL)

function(panda_target_scripts target)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "LANGUAGE;DIRECTORY" "")
    if (arg_UNPARSED_ARGUMENTS OR NOT arg_LANGUAGE OR NOT arg_DIRECTORY)
        message(FATAL_ERROR "panda_target_scripts(${target} LANGUAGE <language> DIRECTORY <dir>): both are required")
    endif ()
    if (NOT COMMAND _panda_${arg_LANGUAGE}_scripts)
        get_filename_component(sdk "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../../.." ABSOLUTE)
        file(GLOB languages RELATIVE "${sdk}/languages" "${sdk}/languages/*/language.cmake")
        list(TRANSFORM languages REPLACE "/language\\.cmake$" "")
        list(JOIN languages ", " languages)
        message(FATAL_ERROR
            "The project is written in '${arg_LANGUAGE}', and the PandaSDK at ${sdk} is not packaged for it (it has: "
            "${languages}). Package the SDK for the language: PANDA_SDK_LANGUAGES=${arg_LANGUAGE} "
            "scripts/build_panda_sdk_release.sh in the engine.")
    endif ()
    get_filename_component(directory "${arg_DIRECTORY}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
    cmake_language(CALL _panda_${arg_LANGUAGE}_scripts ${target} "${directory}")
endfunction()

# For the language.cmake of a language: its sources (<file>...) in the project an IDE is given —
# Xcode, Visual Studio — in the folders they have in <directory>. The compiler of some languages is
# called by the build itself, and the IDE would know nothing of their sources: they are listed to
# be read, searched and stopped at, and the target leaves them to that compiler.
function(panda_scripts_show_sources target directory)
    if (NOT CMAKE_GENERATOR MATCHES "^(Xcode|Visual Studio)" OR NOT ARGN)
        return()
    endif ()
    source_group(TREE "${directory}" PREFIX "Scripts" FILES ${ARGN})
    get_target_property(sources ${target} SOURCES)
    foreach (source IN LISTS ARGN)
        if (NOT source IN_LIST sources)
            set_source_files_properties("${source}" PROPERTIES HEADER_FILE_ONLY ON)
            target_sources(${target} PRIVATE "${source}")
        endif ()
    endforeach ()
endfunction()

# For the language.cmake of a language besides C++: what its scripts reach the engine through.
# The C libraries of the game API and of the interface, and the source that names the function
# the classes of the library are registered by (`pandaRegisterScripts`, CBamboo/Scripts.h) to
# the engine.
function(panda_scripts_link_c_api target language)
    if (NOT TARGET PandaSDK::CBamboo OR NOT TARGET PandaSDK::CPandaUI)
        get_filename_component(sdk "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../../.." ABSOLUTE)
        message(FATAL_ERROR
            "The PandaSDK at ${sdk} has no libraries for a project in '${language}' on this platform "
            "(CBamboo, CPandaUI): package the SDK for this platform with the language "
            "(PANDA_SDK_LANGUAGES=${language}, scripts/build_panda_sdk_release.sh in the engine).")
    endif ()
    target_sources(${target} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/PandaScripts.cpp")
    target_compile_features(${target} PRIVATE cxx_std_20)
    target_link_libraries(${target} PRIVATE PandaSDK::CBamboo PandaSDK::CPandaUI PandaSDK::PandaSDK)
endfunction()

function(panda_add_scripts target)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "LANGUAGE;DIRECTORY" "")
    if (arg_UNPARSED_ARGUMENTS OR NOT arg_LANGUAGE)
        message(FATAL_ERROR "panda_add_scripts(${target} LANGUAGE <language> [DIRECTORY <dir>])")
    endif ()
    if (NOT arg_DIRECTORY)
        set(arg_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
    endif ()
    if (NOT CMAKE_CXX_COMPILER)
        message(FATAL_ERROR
            "panda_add_scripts(${target}): the script library is linked with the engine by the C++ compiler, in any "
            "language: write project(${target}) without a list of languages, or with CXX in it.")
    endif ()
    add_library(${target} SHARED)
    panda_target_scripts(${target} LANGUAGE "${arg_LANGUAGE}" DIRECTORY "${arg_DIRECTORY}")
    # Nothing of the library names its entry (pandaLoadScriptBundle of PandaSDK): the linker is
    # told to take it from the archive.
    if (MSVC)
        target_link_options(${target} PRIVATE "/INCLUDE:pandaLoadScriptBundle")
    elseif (APPLE)
        target_link_options(${target} PRIVATE "LINKER:-u,_pandaLoadScriptBundle")
    else ()
        target_link_options(${target} PRIVATE "LINKER:-u,pandaLoadScriptBundle")
    endif ()
    # The runtime of a language keeps what it learned of the library — its types, its thread-local
    # data — so the library stays in the process when the engine lets it go; a build that follows
    # is loaded as a library of its own. macOS keeps such a library by itself, on Windows it holds
    # itself (PandaScripts.cpp).
    if (NOT APPLE AND NOT WIN32)
        target_link_options(${target} PRIVATE "LINKER:-z,nodelete")
    endif ()
    # The engine loads the script library of a project from bin/ of its folder, whatever the
    # configuration.
    get_filename_component(bin "${arg_DIRECTORY}/bin" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
    set_target_properties(${target} PROPERTIES
        ARCHIVE_OUTPUT_DIRECTORY "${bin}"
        LIBRARY_OUTPUT_DIRECTORY "${bin}"
        RUNTIME_OUTPUT_DIRECTORY "${bin}"
    )
    foreach (configuration IN LISTS CMAKE_CONFIGURATION_TYPES)
        string(TOUPPER "${configuration}" configuration)
        set_target_properties(${target} PROPERTIES
            ARCHIVE_OUTPUT_DIRECTORY_${configuration} "${bin}"
            LIBRARY_OUTPUT_DIRECTORY_${configuration} "${bin}"
            RUNTIME_OUTPUT_DIRECTORY_${configuration} "${bin}"
        )
    endforeach ()
endfunction()
