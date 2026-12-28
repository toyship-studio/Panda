# The game of a project, as an export builds it (context/export.md of the engine):
#
#   panda_add_game(<target> BUNDLE_IDENTIFIER <id> [DEVELOPMENT_TEAM <team>])
#
# Called by Export/CMakeLists.txt of a project. The game is one executable: the entry point of the
# project, its scripts, the modules it has enabled and the runtime of the engine — with the
# resources of the engine and the data the editor cooked (Export Game) next to it. Next to that
# CMakeLists.txt lie the entry point, App/ and EntryPoint/, and what Apple asks of an application,
# native/: the Info.plist and the icon.
#
# The scripts are built as the project describes them, by Scripts/<Name>/CMakeLists.txt: what is
# linked with them there is in the game and in the library the editor loads.
#
# <target> is a target like any other: a library, a define, a property of Xcode the game needs is
# added to it after the call.

include_guard(GLOBAL)

function(panda_add_game target)
    cmake_parse_arguments(arg "" "BUNDLE_IDENTIFIER;DEVELOPMENT_TEAM" "" ${ARGN})
    if (arg_UNPARSED_ARGUMENTS OR NOT arg_BUNDLE_IDENTIFIER)
        message(FATAL_ERROR "panda_add_game(${target} BUNDLE_IDENTIFIER <id> [DEVELOPMENT_TEAM <team>])")
    endif ()
    _panda_project(project)
    set(data "${project_ROOT}/.Panda/Cooked/Runtime")
    if (NOT EXISTS "${data}/project.bin")
        message(FATAL_ERROR "The data of the game is not cooked: Export Game of the editor makes it (${data}).")
    endif ()
    _panda_add_application(${target} "${arg_BUNDLE_IDENTIFIER}" "${arg_DEVELOPMENT_TEAM}")
    set_target_properties(${target} PROPERTIES OUTPUT_NAME "${project_NAME}") # the editor runs it by this name
    # The modules go first: what they take of the engine is resolved by the runtime after them.
    _panda_link_modules(${target} "${data}" unused_resources)
    target_link_libraries(${target} PRIVATE PandaSDK::PandaRuntime)
    _panda_include_scripts(${target} "${project_SCRIPTS}")
    _panda_copy_files(${target} "${data}" "${unused_resources}")
endfunction()

# The executable of the platform with the entry point of the project in it: the C++ and
# Objective-C++ sources of App/ and of EntryPoint/<Desktop or IOS>/, where main() is.
function(_panda_add_application target bundle_identifier development_team)
    set(folder "${CMAKE_CURRENT_SOURCE_DIR}")
    set(entry_point "${folder}/EntryPoint/Desktop")
    if (IOS)
        set(entry_point "${folder}/EntryPoint/IOS")
    endif ()
    file(GLOB_RECURSE sources CONFIGURE_DEPENDS
        "${folder}/App/*.cpp" "${folder}/App/*.mm" "${entry_point}/*.cpp" "${entry_point}/*.mm")
    if (NOT APPLE)
        list(FILTER sources EXCLUDE REGEX "\\.mm$")
    endif ()

    if (ANDROID)
        add_library(${target} SHARED ${sources})
        return()
    elseif (WIN32)
        add_executable(${target} WIN32 ${sources}) # no console
        if (MSVC)
            target_link_options(${target} PRIVATE "/ENTRY:mainCRTStartup") # and yet main(), not WinMain
        endif ()
        return()
    elseif (NOT APPLE)
        add_executable(${target} ${sources})
        return()
    endif ()

    panda_keep_xcode_choice(bundle_identifier PRODUCT_BUNDLE_IDENTIFIER)
    if (IOS)
        set(native "${folder}/native/IOS")
        set(icons "${native}/Assets.xcassets")
    else ()
        set(native "${folder}/native/OSX")
        set(icons "${native}/AssetsOSX.xcassets")
    endif ()
    set(resources "")
    foreach (resource "${icons}" "${native}/LaunchScreen.storyboard")
        if (EXISTS "${resource}")
            list(APPEND resources "${resource}")
        endif ()
    endforeach ()
    add_executable(${target} MACOSX_BUNDLE ${sources} ${resources})
    set_target_properties(${target} PROPERTIES
        MACOSX_BUNDLE_INFO_PLIST "${native}/Info.plist"
        RESOURCE "${resources}"
        XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "${bundle_identifier}"
    )
    if (EXISTS "${icons}")
        set_target_properties(${target} PROPERTIES XCODE_ATTRIBUTE_ASSETCATALOG_COMPILER_APPICON_NAME "AppIcon")
    endif ()
    if (NOT IOS)
        return()
    endif ()
    set_target_properties(${target} PROPERTIES
        BUILD_RPATH "@executable_path"
        XCODE_ATTRIBUTE_CODE_SIGN_IDENTITY "iPhone Developer"
        XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2" # the iPhone and the iPad
    )
    panda_keep_xcode_choice(development_team DEVELOPMENT_TEAM)
    if (development_team)
        set_target_properties(${target} PROPERTIES
            XCODE_ATTRIBUTE_CODE_SIGN_STYLE "Automatic"
            XCODE_ATTRIBUTE_DEVELOPMENT_TEAM "${development_team}"
        )
    endif ()
endfunction()

# The scripts of the project, by their own CMakeLists.txt: with PANDA_GAME set, its
# panda_add_scripts makes them a part of that target instead of a library (PandaScripts.cmake).
function(_panda_include_scripts target folder)
    file(GLOB_RECURSE sources "${folder}/src/*")
    if (NOT sources)
        message(STATUS "The game has no scripts: there is nothing in ${folder}/src")
        return()
    endif ()
    set(PANDA_GAME ${target})
    set(CMAKE_XCODE_GENERATE_TOP_LEVEL_PROJECT_ONLY ON) # no project of Xcode for the scripts alone
    add_subdirectory("${folder}" scripts)
    get_target_property(scripts ${target} PANDA_SCRIPTS)
    if (NOT scripts)
        message(FATAL_ERROR "${folder}/CMakeLists.txt does not call panda_add_scripts: the game would have no scripts.")
    endif ()
endfunction()

# The engine parts of the modules of the SDK (<sdk>/modules/*, context/plugins.md) the project has
# enabled — the cook lists them in modules.txt —, compiled from their sources, and the source that
# registers them to the engine. <unused_resources> gets the resource folders of the others: the
# resources of the SDK have those of every module.
function(_panda_link_modules target data unused_resources)
    get_filename_component(sdk "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../../.." ABSOLUTE)
    set(enabled "")
    if (EXISTS "${data}/modules.txt")
        file(STRINGS "${data}/modules.txt" enabled)
    endif ()
    set(unused "")
    file(GLOB manifests "${sdk}/modules/*/module.json")
    foreach (manifest IN LISTS manifests)
        get_filename_component(folder "${manifest}" DIRECTORY)
        file(READ "${manifest}" manifest)
        string(JSON id GET "${manifest}" id)
        if (id IN_LIST enabled)
            string(MAKE_C_IDENTIFIER "${id}" name)
            add_subdirectory("${folder}" "modules/${name}")
        else ()
            file(GLOB resources RELATIVE "${folder}/engine/resources" "${folder}/engine/resources/*")
            list(APPEND unused ${resources})
        endif ()
    endforeach ()
    set(${unused_resources} "${unused}" PARENT_SCOPE)

    # What panda_package told of each module it made (PandaPackage.cmake).
    foreach (property TARGETS ENTRIES IDS VERSIONS)
        get_property(${property} GLOBAL PROPERTY PANDA_STATIC_MODULE_${property})
    endforeach ()
    set(declarations "")
    set(calls "")
    foreach (entry id version IN ZIP_LISTS ENTRIES IDS VERSIONS)
        string(APPEND declarations "void ${entry}(Panda::Extensions &);\n")
        string(APPEND calls "    Panda::GameContext::getPackageLoader().loadStatic(\"${id}\", \"${version}\", ${entry});\n")
    endforeach ()
    set(source "${CMAKE_CURRENT_BINARY_DIR}/PandaModules.cpp")
    file(CONFIGURE OUTPUT "${source}" CONTENT
"// Written by panda_add_game (PandaGame.cmake of the PandaSDK): the modules the game is linked with.
#include <Panda/Extensions/Extensions.hpp>
#include <Panda/GameLogic/GameContext.hpp>
#include <Panda/Packages/PackageLoader.hpp>

${declarations}
extern \"C\" void pandaRegisterModules() {
${calls}}
" @ONLY)
    target_sources(${target} PRIVATE "${source}")
    target_link_libraries(${target} PRIVATE ${TARGETS})
endfunction()

# The files of the game next to its executable (in Resources/ of an application of macOS), put
# there by PandaGameFiles.cmake: the resources of the engine without the folders <unused>, the
# data of the game, and what the packages of the scripts need when it runs.
#
# This is done by every build, whether it links the game or not: the data is another one after
# each cook.
function(_panda_copy_files target data unused)
    get_filename_component(sdk "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../../.." ABSOLUTE)
    set(resources "$<TARGET_FILE_DIR:${target}>")
    set(libraries "$<TARGET_FILE_DIR:${target}>")
    if (IOS)
        string(APPEND libraries "/Frameworks")
    elseif (APPLE)
        string(APPEND resources "/../Resources")
        string(APPEND libraries "/../Frameworks")
    endif ()
    get_target_property(packages ${target} PANDA_PACKAGES) # the folder of them, where the language has any
    if (NOT packages)
        set(packages "")
    endif ()
    list(JOIN unused "," unused)
    set(copy COMMAND "${CMAKE_COMMAND}"
        "-DSDK=${sdk}" "-DSHADERS=${PandaSDK_ENGINE_SHADER_RESOURCES_DIR}" "-DUNUSED=${unused}"
        "-DDATA=${data}" "-DPACKAGES=${packages}" "-DRESOURCES=${resources}" "-DLIBRARIES=${libraries}"
        -P "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/PandaGameFiles.cmake")
    if (APPLE)
        # They are signed with the application: a step of the game itself, before Xcode signs it.
        add_custom_command(TARGET ${target} POST_BUILD ${copy} COMMENT "Copying the files of the game" VERBATIM)
    else ()
        add_custom_target(${target}_files ${copy} COMMENT "Copying the files of the game" VERBATIM)
        add_dependencies(${target} ${target}_files)
        if (packages)
            get_target_property(scripts ${target} PANDA_SCRIPTS)
            add_dependencies(${target}_files ${scripts})
        endif ()
    endif ()
endfunction()

# panda_keep_xcode_choice(<variable> <build setting>): cmake writes the Xcode project anew at every
# export, and a build setting that was changed in Xcode itself — the bundle identifier, the team of
# Signing & Capabilities — would be put back to what CMakeLists.txt says each time. With this call
# it stays: where the project in the build folder holds another value than CMakeLists.txt gave it
# the last time, somebody chose that value in Xcode, and the variable takes it. A value nobody
# touched there follows CMakeLists.txt as before, and choosing in Xcode the value of CMakeLists.txt
# again hands the setting back to the file. The choice lives with the Xcode project: it is in no
# file of the game, and a build folder that is removed takes it along.
function(panda_keep_xcode_choice VARIABLE SETTING)
    set(_from_file "${${VARIABLE}}")
    set(_project "${CMAKE_BINARY_DIR}/${CMAKE_PROJECT_NAME}.xcodeproj/project.pbxproj")
    if (CMAKE_GENERATOR STREQUAL "Xcode" AND EXISTS "${_project}")
        file(READ "${_project}" _text)
        # The first one: the configurations of the game repeat it. Xcode puts a value into quotes
        # when it has characters a bare one may not have.
        if (_text MATCHES "[ \t]${SETTING} = \"?([^\";\n]*)\"?;")
            set(_in_xcode "${CMAKE_MATCH_1}")
            if (NOT _in_xcode STREQUAL "${PANDA_XCODE_GIVEN_${SETTING}}")
                set(${VARIABLE} "${_in_xcode}" PARENT_SCOPE)
                if (NOT _in_xcode STREQUAL _from_file)
                    message(STATUS "${SETTING} is \"${_in_xcode}\", as chosen in Xcode (CMakeLists.txt says \"${_from_file}\")")
                endif ()
            endif ()
        endif ()
    endif ()
    set(PANDA_XCODE_GIVEN_${SETTING} "${_from_file}" CACHE INTERNAL "What CMakeLists.txt gave ${SETTING} at the last configure")
endfunction()
