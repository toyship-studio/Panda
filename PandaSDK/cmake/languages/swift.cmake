# A game project written in Swift (context/bindings.md of the engine).
#
#   panda_add_swift_scripts(<target>
#       SOURCES <file.swift>...
#       SCREENS <Script>[=<function>]...
#   )
#
# The script library of a project whose sources are Swift: what add_library(<target> SHARED …)
# linked with PandaSDK::PandaSDK is for a project in C++. A project is written in one language:
# the sources are Swift, and the code that stands between them and the engine comes from here.
#
# What Swift reaches so far is the interface (the module PandaUI). A screen is a root view the
# sources make; `<Script>=<function>` gives the project a script of that name — the kind a world
# lists on an entity — that shows, in the window of the game and while the script lives, the view
# the function returns. The function is one of the sources that takes no arguments, or a view
# class made without arguments, and `<Script>` alone is a script of the name of its function:
# `SCREENS MainMenu=makeMainMenu Hud`.
#
# Needs a PandaSDK packaged with the Swift bindings (PANDAUI_BINDINGS=swift) and swiftc. Nothing
# of Swift is looked for until this function is called: a project in C++ never meets it.

function(panda_add_swift_scripts target)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "" "SOURCES;SCREENS")
    if (arg_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR "panda_add_swift_scripts(${target}): unknown arguments: ${arg_UNPARSED_ARGUMENTS}")
    endif ()
    if (NOT arg_SOURCES)
        message(FATAL_ERROR "panda_add_swift_scripts(${target}): SOURCES names the Swift sources of the project")
    endif ()
    foreach (source IN LISTS arg_SOURCES)
        if (NOT source MATCHES "\\.swift$")
            message(FATAL_ERROR
                "panda_add_swift_scripts(${target}): ${source} is not a Swift source. A project is written in one "
                "language: its scripts are Swift (this function) or C++ (add_library with PandaSDK::PandaSDK), not both.")
        endif ()
    endforeach ()

    get_filename_component(sdk "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../../../.." ABSOLUTE)
    set(functions "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/swift/PandaUISwift.cmake")
    set(module_sources_directory "${sdk}/bindings/swift/PandaUI")
    if (NOT TARGET PandaSDK::CPandaUI OR NOT EXISTS "${functions}" OR NOT IS_DIRECTORY "${module_sources_directory}")
        message(FATAL_ERROR
            "panda_add_swift_scripts(${target}): the PandaSDK at ${sdk} was packaged without the Swift bindings. "
            "Package it with them: PANDA_SDK_BINDINGS=swift scripts/build_panda_sdk_release.sh in the engine "
            "(-DPANDAUI_BINDINGS=swift for a build tree of your own).")
    endif ()
    include("${functions}")

    # The module PandaUI: built from the sources of the package by the Swift compiler of this
    # machine — a compiled Swift module is of one compiler version, its sources of any.
    if (NOT TARGET PandaUISwift)
        file(GLOB module_sources "${module_sources_directory}/*.swift")
        pandaui_add_swift_module(PandaUISwift
            MODULE_NAME PandaUI
            SOURCES ${module_sources}
            IMPORT_DIRECTORIES "${sdk}/include/CPandaUI"
            LINK_LIBRARIES PandaSDK::CPandaUI
        )
    endif ()

    # The screens: for each a C function the Swift library gets (PandaUISwift.cmake) and a script
    # of the engine that calls it (swift/Screens.cpp.in).
    set(root_views "")
    set(PANDA_SWIFT_SCREENS "")
    foreach (screen IN LISTS arg_SCREENS)
        if (screen MATCHES "^([A-Za-z_][A-Za-z0-9_]*)(=([A-Za-z_][A-Za-z0-9_.]*))?$")
            set(script "${CMAKE_MATCH_1}")
            set(function "${CMAKE_MATCH_3}")
            if (NOT function)
                set(function "${script}")
            endif ()
        else ()
            message(FATAL_ERROR
                "panda_add_swift_scripts(${target}): a screen is <Script> or <Script>=<Swift function>, not '${screen}'")
        endif ()
        list(APPEND root_views "panda_swift_screen_${script}=${function}")
        string(APPEND PANDA_SWIFT_SCREENS "PANDA_SWIFT_SCREEN(${script})\n")
    endforeach ()
    pandaui_add_swift_library(${target}_swift
        MODULE_NAME ${target}
        SOURCES ${arg_SOURCES}
        ROOT_VIEWS ${root_views}
    )
    set(host "${CMAKE_CURRENT_BINARY_DIR}/${target}_swift.swift/Screens.cpp")
    configure_file("${CMAKE_CURRENT_FUNCTION_LIST_DIR}/swift/Screens.cpp.in" "${host}" @ONLY)

    add_library(${target} SHARED "${host}")
    target_compile_features(${target} PRIVATE cxx_std_20)
    # The Swift library brings the module PandaUI and, with it, CPandaUI (CPandaUI/Host.hpp).
    target_link_libraries(${target} PRIVATE ${target}_swift PandaSDK::PandaSDK)
    # Nothing here names the entry of a script library (pandaLoadScriptBundle of PandaSDK): the
    # linker is told to take it from the archive.
    if (APPLE)
        target_link_options(${target} PRIVATE "LINKER:-u,_pandaLoadScriptBundle")
    else ()
        target_link_options(${target} PRIVATE "LINKER:-u,pandaLoadScriptBundle")
    endif ()
    # The engine loads the script library of a project from bin/ of its folder, whatever the
    # configuration.
    set(bin "${CMAKE_CURRENT_SOURCE_DIR}/bin")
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
