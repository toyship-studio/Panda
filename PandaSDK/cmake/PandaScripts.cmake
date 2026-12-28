# The scripts of a project (context/bindings.md of the engine). A project is written in one
# language — the `"language"` of its .Panda/project.json — and its scripts lie in Scripts/<Name>/.
#
#   panda_add_scripts(<target>)
#       the scripts of the project the CMakeLists.txt is in, as a target: a library is linked with
#       them, a define given to them. Called by Scripts/<Name>/CMakeLists.txt, which is the same in
#       every language. The editor builds that file, and the target is the library it loads; an
#       export includes it, and the target is a part of the game (panda_add_game, PandaGame.cmake).
#
#   panda_target_scripts(<target> LANGUAGE <language> DIRECTORY <dir>)
#       scripts as a part of another target: what panda_add_scripts is made of.
#
# A language is a folder of the package (<sdk>/languages/<language>): its language.cmake says how
# its sources become a part of a target. C++ is one of them, and the one every package has.
# Nothing of a language is looked for until a project asks for it here: a project in C++ never
# meets the tools of another one.

include_guard(GLOBAL)

# The project the CMakeLists.txt is in — the folder with .Panda/project.json, this one or one
# above it: <prefix>_ROOT, that folder; <prefix>_NAME; <prefix>_LANGUAGE (a project that names none
# is written in C++); <prefix>_SCRIPTS, the folder of its scripts.
function(_panda_project prefix)
    set(root "${CMAKE_CURRENT_SOURCE_DIR}")
    while (NOT EXISTS "${root}/.Panda/project.json")
        get_filename_component(above "${root}" DIRECTORY)
        if (above STREQUAL root)
            message(FATAL_ERROR "${CMAKE_CURRENT_SOURCE_DIR} is not in a project of Panda: no .Panda/project.json above it.")
        endif ()
        set(root "${above}")
    endwhile ()
    file(READ "${root}/.Panda/project.json" settings)
    string(JSON name ERROR_VARIABLE error GET "${settings}" name)
    if (error)
        message(FATAL_ERROR "${root}/.Panda/project.json does not name the project: ${error}")
    endif ()
    string(JSON language ERROR_VARIABLE error GET "${settings}" language)
    if (error)
        set(language cpp)
    endif ()
    set(${prefix}_ROOT "${root}" PARENT_SCOPE)
    set(${prefix}_NAME "${name}" PARENT_SCOPE)
    set(${prefix}_LANGUAGE "${language}" PARENT_SCOPE)
    set(${prefix}_SCRIPTS "${root}/Scripts/${name}" PARENT_SCOPE)
endfunction()

function(panda_add_scripts target)
    if (ARGC GREATER 1)
        message(FATAL_ERROR
            "panda_add_scripts(${target}) takes no other argument: the language and the folder of the scripts are those "
            "of the project (.Panda/project.json).")
    endif ()
    if (NOT CMAKE_CXX_COMPILER)
        message(FATAL_ERROR
            "panda_add_scripts(${target}): the scripts are linked with the engine by the C++ compiler, in any language: "
            "write project(${target}) without a list of languages, or with CXX in it.")
    endif ()
    _panda_project(project)
    if (PANDA_GAME)
        # Its objects go into the game, and what it is linked with, the game is linked with.
        add_library(${target} OBJECT)
        target_link_libraries(${PANDA_GAME} PRIVATE ${target})
        set_property(TARGET ${PANDA_GAME} PROPERTY PANDA_SCRIPTS ${target})
    else ()
        _panda_add_script_library(${target} "${project_NAME}" "${project_SCRIPTS}/bin")
    endif ()
    panda_target_scripts(${target} LANGUAGE "${project_LANGUAGE}" DIRECTORY "${project_SCRIPTS}")
endfunction()

# The library the editor loads: by the name of the project, from bin/ of the scripts, whatever
# the configuration.
function(_panda_add_script_library target name bin)
    add_library(${target} SHARED)
    set_target_properties(${target} PROPERTIES
        OUTPUT_NAME "${name}"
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
    # Nothing of the library names its entry (pandaLoadScriptBundle of PandaSDK): the linker is
    # told to take it from the archive.
    if (MSVC)
        target_link_options(${target} PRIVATE "/INCLUDE:pandaLoadScriptBundle")
    elseif (APPLE)
        target_link_options(${target} PRIVATE "LINKER:-u,_pandaLoadScriptBundle")
    else ()
        target_link_options(${target} PRIVATE "LINKER:-u,pandaLoadScriptBundle")
    endif ()
endfunction()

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

# For the language.cmake of a language whose packages depend on the engine by its sources: the
# folder of the SDK that has them, copied into the project (Scripts/<Name>/sdk). The manifest of
# the project names them there by path — it holds no path of a machine, and an editor finds the
# engine where the build does. A file is written only when it differs, what an older SDK had is
# removed, and a change of the SDK configures the build again.
function(panda_scripts_copy_sdk folder into)
    file(GLOB_RECURSE files RELATIVE "${folder}" "${folder}/*")
    foreach (file IN LISTS files)
        configure_file("${folder}/${file}" "${into}/${file}" COPYONLY)
    endforeach ()
    file(GLOB_RECURSE there RELATIVE "${into}" "${into}/*")
    foreach (file IN LISTS there)
        if (NOT file IN_LIST files)
            file(REMOVE "${into}/${file}")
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
    # The runtime of a language keeps what it learned of a library — its types, its thread-local
    # data — so the script library stays in the process when the engine lets it go; a build that
    # follows is loaded as a library of its own. macOS keeps such a library by itself, on Windows
    # it holds itself (PandaScripts.cpp).
    get_target_property(type ${target} TYPE)
    if (type STREQUAL "SHARED_LIBRARY" AND NOT APPLE AND NOT WIN32)
        target_link_options(${target} PRIVATE "LINKER:-z,nodelete")
    endif ()
endfunction()
