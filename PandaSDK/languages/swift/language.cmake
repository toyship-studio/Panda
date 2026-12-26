# A game project written in Swift (panda_add_scripts and panda_target_scripts of the SDK call
# this; context/bindings.md of the engine).
#
# The sources are Scripts/<Name>/src/**/*.swift: one Swift module, built with the modules `Bamboo`
# (the game API, scripts and their fields) and `PandaUI` (the interface). A class of the sources
# that derives from Script — or from another script of the project — is a script of the project:
# the build writes their list, and the engine learns of them when it takes the library.
#
# Needs swiftc (Swift 6.2 or newer). The modules of the SDK come as sources and are compiled
# here, by the Swift compiler of this machine: a compiled Swift module is of one compiler version.

function(_panda_swift_scripts target directory)
    get_filename_component(sdk "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../.." ABSOLUTE)
    set(modules "${sdk}/bindings/swift")
    if (NOT EXISTS "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/PandaUISwift.cmake"
            OR NOT IS_DIRECTORY "${modules}/PandaUI" OR NOT IS_DIRECTORY "${modules}/Bamboo")
        message(FATAL_ERROR "The PandaSDK at ${sdk} has the folder of Swift without the sources of its modules: package it again.")
    endif ()
    include("${CMAKE_CURRENT_FUNCTION_LIST_DIR}/PandaUISwift.cmake")

    if (NOT TARGET PandaUISwift)
        file(GLOB sources "${modules}/PandaUI/*.swift")
        pandaui_add_swift_module(PandaUISwift
            MODULE_NAME PandaUI
            SOURCES ${sources}
            IMPORT_DIRECTORIES "${sdk}/include/CPandaUI"
            LINK_LIBRARIES PandaSDK::CPandaUI
        )
    endif ()
    if (NOT TARGET BambooSwift)
        file(GLOB sources "${modules}/Bamboo/*.swift")
        # The game API names types of the interface: the module imports the module PandaUI, and
        # the header of its C ABI includes the one of PandaUI's (<CPandaUI/CPandaUI.h>).
        pandaui_add_swift_module(BambooSwift
            MODULE_NAME Bamboo
            SOURCES ${sources}
            IMPORTS PandaUISwift
            IMPORT_DIRECTORIES "${sdk}/include/CBamboo" "${sdk}/include"
            LINK_LIBRARIES PandaSDK::CBamboo
        )
    endif ()

    file(GLOB_RECURSE sources CONFIGURE_DEPENDS "${directory}/src/*.swift")
    if (NOT sources)
        message(FATAL_ERROR "The project has no Swift sources: ${directory}/src/*.swift")
    endif ()
    # The script classes of the sources, listed anew when a source changes.
    set(work "${CMAKE_CURRENT_BINARY_DIR}/${target}.scripts")
    set(list "${work}/Scripts.swift")
    string(REPLACE ";" "\n" lines "${sources}")
    file(GENERATE OUTPUT "${work}/sources.txt" CONTENT "${lines}\n")
    add_custom_command(
        OUTPUT "${list}"
        COMMAND "${CMAKE_COMMAND}" "-DSOURCES=${work}/sources.txt" "-DOUTPUT=${list}"
            -P "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/Scripts.cmake"
        DEPENDS ${sources} "${work}/sources.txt" "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/Scripts.cmake"
        VERBATIM
        COMMENT "Listing the script classes of ${target}"
    )
    string(MAKE_C_IDENTIFIER "${target}" module)
    pandaui_add_swift_module(${target}_swift
        MODULE_NAME "${module}"
        SOURCES ${sources} "${list}"
        IMPORTS PandaUISwift BambooSwift
    )
    target_link_libraries(${target} PRIVATE ${target}_swift)
    panda_scripts_show_sources(${target} "${directory}/src" ${sources})
    panda_scripts_link_c_api(${target} swift)
endfunction()
