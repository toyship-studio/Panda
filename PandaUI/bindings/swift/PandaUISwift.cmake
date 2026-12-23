# Swift over PandaUI in any build tree. The modules are compiled by `swiftc` in custom commands, so
# no generator has to know Swift: a tree of Unix Makefiles — the one the engine and its SDK are
# built in — builds them as a tree of Ninja does. Included by PandaUI/bindings/swift and by the
# package of the SDK; the functions:
#
#   pandaui_add_swift_module(<target> MODULE_NAME <name> SOURCES <file>...)
#       a Swift module as a static library, linked by naming <target>;
#   pandaui_add_swift_library(<target> SOURCES <file>... [ROOT_VIEWS <symbol>=<function>...])
#       the Swift sources of an interface built on the module PandaUI, with the functions the
#       host of the interface takes its root views from.

include_guard(GLOBAL)

# The compiler, and what a program linked by the C++ compiler needs to find the Swift runtime.
function(_pandaui_swift_toolchain)
    if (PANDAUI_SWIFT_TOOLCHAIN_OF STREQUAL "${PANDAUI_SWIFTC}" AND PANDAUI_SWIFTC)
        return()
    endif ()
    find_program(PANDAUI_SWIFTC NAMES swiftc DOC "The Swift compiler the Swift module of PandaUI is built with")
    if (NOT PANDAUI_SWIFTC)
        message(FATAL_ERROR
            "The Swift bindings of PandaUI are built by swiftc, and none was found. Install Swift 6 "
            "(swift.org, or Xcode on a Mac) or name the compiler with -DPANDAUI_SWIFTC=<swiftc>.")
    endif ()
    # Swift is linked into a C++ program here, by the linker of that program. On a Mac the objects
    # of Swift name the libraries of the runtime themselves and the linker needs only where they
    # are. Elsewhere the list has to be taken out of the objects and a start file added, which is
    # not set up: there the sources are compiled by a Swift target of the project itself
    # (PANDAUI_SWIFT_MODULE=OFF gives the sources alone).
    if (NOT APPLE)
        message(FATAL_ERROR
            "Building the Swift module of PandaUI by swiftc is set up for macOS only. On this platform compile the "
            "sources (the property PANDAUI_SWIFT_SOURCES of the target PandaUISwiftSources, with "
            "-DPANDAUI_SWIFT_MODULE=OFF) in a Swift target of your own, linked with CPandaUI.")
    endif ()
    execute_process(
        COMMAND "${PANDAUI_SWIFTC}" -print-target-info
        OUTPUT_VARIABLE info
        ERROR_VARIABLE error
        RESULT_VARIABLE result
    )
    if (NOT result EQUAL 0)
        message(FATAL_ERROR "${PANDAUI_SWIFTC} -print-target-info failed: ${error}")
    endif ()
    set(directories "")
    if (CMAKE_OSX_SYSROOT AND IS_DIRECTORY "${CMAKE_OSX_SYSROOT}/usr/lib/swift")
        list(APPEND directories "${CMAKE_OSX_SYSROOT}/usr/lib/swift")
    endif ()
    string(JSON count LENGTH "${info}" paths runtimeLibraryPaths)
    if (count GREATER 0)
        math(EXPR last "${count} - 1")
        foreach (index RANGE ${last})
            string(JSON directory GET "${info}" paths runtimeLibraryPaths ${index})
            if (IS_DIRECTORY "${directory}")
                list(APPEND directories "${directory}")
            endif ()
        endforeach ()
    endif ()
    set(PANDAUI_SWIFT_RUNTIME_DIRECTORIES "${directories}" CACHE INTERNAL "Where the linker finds the libraries of the Swift runtime")
    set(PANDAUI_SWIFT_TOOLCHAIN_OF "${PANDAUI_SWIFTC}" CACHE INTERNAL "The swiftc PANDAUI_SWIFT_RUNTIME_DIRECTORIES was asked of")
endfunction()

# The arguments every compilation of Swift gets here: the language mode, the platform the build
# is for, the optimization of the configuration.
function(_pandaui_swift_flags result)
    set(flags -swift-version 6 -parse-as-library)
    if (APPLE)
        set(architecture "${CMAKE_OSX_ARCHITECTURES}")
        if (NOT architecture)
            set(architecture "${CMAKE_SYSTEM_PROCESSOR}")
        endif ()
        list(LENGTH architecture architectures)
        if (NOT architectures EQUAL 1)
            message(FATAL_ERROR "The Swift module of PandaUI is built for one architecture; CMAKE_OSX_ARCHITECTURES is '${CMAKE_OSX_ARCHITECTURES}'.")
        endif ()
        if (NOT CMAKE_SYSTEM_NAME STREQUAL "Darwin")
            message(FATAL_ERROR "The Swift module of PandaUI is built for macOS only so far (this build is for ${CMAKE_SYSTEM_NAME}).")
        endif ()
        if (CMAKE_OSX_DEPLOYMENT_TARGET)
            list(APPEND flags -target "${architecture}-apple-macosx${CMAKE_OSX_DEPLOYMENT_TARGET}")
        endif ()
        if (CMAKE_OSX_SYSROOT AND IS_DIRECTORY "${CMAKE_OSX_SYSROOT}")
            list(APPEND flags -sdk "${CMAKE_OSX_SYSROOT}")
        endif ()
    endif ()
    # One element of the list until the command is written: the two arguments of Debug are split then.
    list(APPEND flags "$<IF:$<CONFIG:Debug>,-Onone$<SEMICOLON>-g,-O>")
    set(${result} "${flags}" PARENT_SCOPE)
endfunction()

# pandaui_add_swift_module(<target>
#     MODULE_NAME <name>              what `import` names
#     SOURCES <file.swift>...
#     [IMPORTS <target>...]           the modules made by this function that the sources import
#     [IMPORT_DIRECTORIES <dir>...]   where the module maps of the C modules they import are
#     [LINK_LIBRARIES <library>...]   what a program that links the module links with it
#     [DEPENDS <target or file>...]   what has to be built before the sources are compiled
# )
#
# <target> is an interface library: linking it links the static library of the module, what the
# module links and the Swift runtime.
function(pandaui_add_swift_module target)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "MODULE_NAME" "SOURCES;IMPORTS;IMPORT_DIRECTORIES;LINK_LIBRARIES;DEPENDS")
    if (NOT arg_MODULE_NAME OR NOT arg_SOURCES)
        message(FATAL_ERROR "pandaui_add_swift_module(${target}): MODULE_NAME and SOURCES are required")
    endif ()
    _pandaui_swift_toolchain()
    _pandaui_swift_flags(flags)

    set(directory "${CMAKE_CURRENT_BINARY_DIR}/${target}.swift")
    set(library "${directory}/${CMAKE_STATIC_LIBRARY_PREFIX}${target}${CMAKE_STATIC_LIBRARY_SUFFIX}")
    set(module "${directory}/${arg_MODULE_NAME}.swiftmodule")

    set(sources "")
    foreach (source IN LISTS arg_SOURCES)
        get_filename_component(source "${source}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
        list(APPEND sources "${source}")
    endforeach ()

    # A module the sources import is found by its folder, and so is every module it imports.
    set(import_directories ${arg_IMPORT_DIRECTORIES})
    set(depends ${arg_DEPENDS})
    foreach (import IN LISTS arg_IMPORTS)
        if (NOT TARGET ${import})
            message(FATAL_ERROR "pandaui_add_swift_module(${target}): the module ${import} is not a target")
        endif ()
        get_target_property(directories ${import} PANDAUI_SWIFT_IMPORT_DIRECTORIES)
        get_target_property(files ${import} PANDAUI_SWIFT_MODULE_FILES)
        if (NOT directories OR NOT files)
            message(FATAL_ERROR "pandaui_add_swift_module(${target}): ${import} was not made by pandaui_add_swift_module")
        endif ()
        list(APPEND import_directories ${directories})
        list(APPEND depends ${import}_swiftmodule ${files})
    endforeach ()
    list(REMOVE_DUPLICATES import_directories)
    set(imports "")
    foreach (import_directory IN LISTS import_directories)
        list(APPEND imports -I "${import_directory}")
    endforeach ()

    add_custom_command(
        OUTPUT "${library}" "${module}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${directory}"
        COMMAND "${PANDAUI_SWIFTC}" ${flags}
            -module-name "${arg_MODULE_NAME}"
            -emit-module -emit-module-path "${module}"
            -static -emit-library -o "${library}"
            ${imports}
            ${sources}
        DEPENDS ${sources} ${depends}
        COMMAND_EXPAND_LISTS
        VERBATIM
        COMMENT "Building the Swift module ${arg_MODULE_NAME}"
    )
    add_custom_target(${target}_swiftmodule DEPENDS "${library}" "${module}")

    add_library(${target} INTERFACE)
    add_dependencies(${target} ${target}_swiftmodule)
    target_link_libraries(${target} INTERFACE "${library}" ${arg_IMPORTS} ${arg_LINK_LIBRARIES})
    target_link_directories(${target} INTERFACE ${PANDAUI_SWIFT_RUNTIME_DIRECTORIES})
    set_target_properties(${target} PROPERTIES
        PANDAUI_SWIFT_IMPORT_DIRECTORIES "${directory};${import_directories}"
        PANDAUI_SWIFT_MODULE_FILES "${module};${library}"
    )
endfunction()

# pandaui_add_swift_library(<target>
#     SOURCES <file.swift>...
#     [MODULE_NAME <name>]                      <target> unless given
#     [ROOT_VIEWS <symbol>=<function>...]
#     [IMPORTS ...] [IMPORT_DIRECTORIES ...] [LINK_LIBRARIES ...] [DEPENDS ...]   as above
# )
#
# The Swift sources of an interface, built on the module PandaUI (the target PandaUISwift). A
# program in another language cannot name a Swift function, so each root view its host shows is
# named here: `<symbol>=<function>` gives the library a C function
#
#     PUView *<symbol>(void);
#
# that calls the Swift function — one of the sources that takes no arguments and returns the
# view, or a view class made without arguments — and returns the view as a reference the host
# owns. The host makes it the root of its window (CPandaUI/Host.hpp) and releases the reference.
function(pandaui_add_swift_library target)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "MODULE_NAME" "SOURCES;ROOT_VIEWS;IMPORTS;IMPORT_DIRECTORIES;LINK_LIBRARIES;DEPENDS")
    if (NOT TARGET PandaUISwift)
        message(FATAL_ERROR "pandaui_add_swift_library(${target}): the Swift module of PandaUI (the target PandaUISwift) is not there")
    endif ()
    if (NOT arg_MODULE_NAME)
        set(arg_MODULE_NAME "${target}")
    endif ()
    set(sources ${arg_SOURCES})
    if (arg_ROOT_VIEWS)
        set(content "// Written by PandaUISwift.cmake: the root views of this library, for the host of the interface.\n\n")
        string(APPEND content "@_spi(Host) import PandaUI\n")
        foreach (root_view IN LISTS arg_ROOT_VIEWS)
            string(FIND "${root_view}" "=" separator)
            if (separator LESS 1)
                message(FATAL_ERROR "pandaui_add_swift_library(${target}): a root view is <symbol>=<Swift function>, not '${root_view}'")
            endif ()
            string(SUBSTRING "${root_view}" 0 ${separator} symbol)
            math(EXPR separator "${separator} + 1")
            string(SUBSTRING "${root_view}" ${separator} -1 function)
            if (NOT symbol MATCHES "^[A-Za-z_][A-Za-z0-9_]*$" OR NOT function MATCHES "^[A-Za-z_][A-Za-z0-9_.]*$")
                message(FATAL_ERROR "pandaui_add_swift_library(${target}): a root view is <symbol>=<Swift function>, not '${root_view}'")
            endif ()
            string(APPEND content "\n")
            string(APPEND content "@_cdecl(\"${symbol}\")\n")
            string(APPEND content "public func _pandaui_root_view_${symbol}() -> OpaquePointer {\n")
            string(APPEND content "    let reference = MainActor.assumeIsolated { () -> UInt in\n")
            string(APPEND content "        let view: View = ${function}()\n")
            string(APPEND content "        return UInt(bitPattern: view.retainedHandle())\n")
            string(APPEND content "    }\n")
            string(APPEND content "    return OpaquePointer(bitPattern: reference)!\n")
            string(APPEND content "}\n")
        endforeach ()
        set(root_views "${CMAKE_CURRENT_BINARY_DIR}/${target}.swift/RootViews.swift")
        file(GENERATE OUTPUT "${root_views}" CONTENT "${content}")
        list(APPEND sources "${root_views}")
    endif ()
    pandaui_add_swift_module(${target}
        MODULE_NAME "${arg_MODULE_NAME}"
        SOURCES ${sources}
        IMPORTS PandaUISwift ${arg_IMPORTS}
        IMPORT_DIRECTORIES ${arg_IMPORT_DIRECTORIES}
        LINK_LIBRARIES ${arg_LINK_LIBRARIES}
        DEPENDS ${arg_DEPENDS}
    )
endfunction()
