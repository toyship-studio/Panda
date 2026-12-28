# The game of a project, as an export builds it (context/editor-builds.md of the engine):
#
#   panda_add_game(<target> BUNDLE_IDENTIFIER <id> [DEVELOPMENT_TEAM <team>])
#
# Called by Export/CMakeLists.txt of a project. The game is one executable: the sources that lie
# next to that file, with main() among them, the scripts of the project and the engine. All its
# files are the folder Data the editor cooked (Export Game): it lies next to the executable, in the
# resources of an application of macOS and iOS. What Apple asks of an application, the Info.plist
# and the icon, is in Export/native/.
#
# The scripts are built as the project describes them, by Scripts/<Name>/CMakeLists.txt: what is
# linked with them there is in the game and in the library the editor loads.
#
# <target> is a target like any other: a source, a library, a define, a property of Xcode the game
# needs is added to it after the call.

include_guard(GLOBAL)

function(panda_add_game target)
    cmake_parse_arguments(arg "" "BUNDLE_IDENTIFIER;DEVELOPMENT_TEAM" "" ${ARGN})
    if (arg_UNPARSED_ARGUMENTS OR NOT arg_BUNDLE_IDENTIFIER)
        message(FATAL_ERROR "panda_add_game(${target} BUNDLE_IDENTIFIER <id> [DEVELOPMENT_TEAM <team>])")
    endif ()
    _panda_project(project)
    set(data "${project_ROOT}/.Panda/Cooked/Data")
    if (NOT EXISTS "${data}")
        message(FATAL_ERROR "The data of the game is not cooked: Export Game of the editor makes it (${data}).")
    endif ()
    file(GLOB sources CONFIGURE_DEPENDS "*.cpp" "*.c" "*.hpp" "*.h")
    if (APPLE)
        file(GLOB native CONFIGURE_DEPENDS "*.mm" "*.m")
        _panda_add_application(${target} "${arg_BUNDLE_IDENTIFIER}" "${arg_DEVELOPMENT_TEAM}" ${sources} ${native})
        # A resource of the application: Xcode copies it, and signs it with the rest.
        target_sources(${target} PRIVATE "${data}")
        set_source_files_properties("${data}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    else ()
        add_executable(${target} ${sources})
        # At every build, whether it links the game or not: the data is another one after each cook.
        set(folder "$<TARGET_FILE_DIR:${target}>/Data")
        add_custom_target(${target}_data
            COMMAND "${CMAKE_COMMAND}" -E rm -rf "${folder}"
            COMMAND "${CMAKE_COMMAND}" -E copy_directory "${data}" "${folder}"
            COMMENT "Copying the data of the game" VERBATIM)
        add_dependencies(${target} ${target}_data)
    endif ()
    if (WIN32)
        set_target_properties(${target} PROPERTIES WIN32_EXECUTABLE ON) # no console
        if (MSVC)
            target_link_options(${target} PRIVATE "/ENTRY:mainCRTStartup") # and yet main(), not WinMain
        endif ()
    endif ()
    set_target_properties(${target} PROPERTIES
        OUTPUT_NAME "${project_NAME}" # the editor runs it by this name
        LINKER_LANGUAGE CXX
    )
    # The engine goes after the scripts: a linker may read the libraries once, in their order.
    _panda_include_scripts(${target} "${project_SCRIPTS}")
    target_link_libraries(${target} PRIVATE PandaSDK::PandaRuntime)
endfunction()

# An application of macOS or iOS: what Xcode needs besides the sources.
function(_panda_add_application target bundle_identifier development_team)
    panda_keep_xcode_choice(bundle_identifier PRODUCT_BUNDLE_IDENTIFIER)
    if (IOS)
        set(native "${CMAKE_CURRENT_SOURCE_DIR}/native/IOS")
        set(icons "${native}/Assets.xcassets")
    else ()
        set(native "${CMAKE_CURRENT_SOURCE_DIR}/native/OSX")
        set(icons "${native}/AssetsOSX.xcassets")
    endif ()
    set(resources "")
    foreach (resource "${icons}" "${native}/LaunchScreen.storyboard")
        if (EXISTS "${resource}")
            list(APPEND resources "${resource}")
        endif ()
    endforeach ()
    add_executable(${target} MACOSX_BUNDLE ${ARGN} ${resources})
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
