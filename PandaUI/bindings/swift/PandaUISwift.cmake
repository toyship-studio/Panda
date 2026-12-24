# Swift over PandaUI in any build tree. The modules are compiled by `swiftc` in custom commands, so
# no generator has to know Swift: a tree of Unix Makefiles — the one the engine and its SDK are
# built in — builds them as a tree of Ninja does. Included by PandaUI/bindings/swift and by the
# package of the SDK; the functions:
#
#   pandaui_add_swift_module(<target> MODULE_NAME <name> SOURCES <file>...)
#       a Swift module as a static library, linked by naming <target>;
#   pandaui_add_swift_library(<target> SOURCES <file>... [ROOT_VIEWS <symbol>=<function>...])
#       the Swift sources of an interface built on the module PandaUI, with the functions the
#       host of the interface takes its root views from;
#   pandaui_find_swift(<info> <why>)
#       whether this machine has a compiler for the modules (the first two stop without one).

include_guard(GLOBAL)

# What swiftc is told of the platform the build is for: `-target <triple>` and `-sdk <folder>`.
# Nothing where swiftc takes the machine it runs on by itself.
function(_pandaui_swift_platform result)
    set(flags "")
    if (APPLE)
        set(architecture "${CMAKE_OSX_ARCHITECTURES}")
        if (NOT architecture)
            set(architecture "${CMAKE_SYSTEM_PROCESSOR}")
        endif ()
        list(LENGTH architecture architectures)
        if (NOT architectures EQUAL 1)
            message(FATAL_ERROR "A Swift module is built for one architecture; CMAKE_OSX_ARCHITECTURES is '${CMAKE_OSX_ARCHITECTURES}'.")
        endif ()
        # The SDK: a folder, or the name a tree of Xcode is given (`iphonesimulator`).
        set(sysroot "${CMAKE_OSX_SYSROOT}")
        if (sysroot AND NOT IS_DIRECTORY "${sysroot}")
            execute_process(
                COMMAND xcrun --sdk "${sysroot}" --show-sdk-path
                OUTPUT_VARIABLE sysroot OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET
            )
            if (NOT IS_DIRECTORY "${sysroot}")
                message(FATAL_ERROR "The SDK '${CMAKE_OSX_SYSROOT}' (CMAKE_OSX_SYSROOT) was not found by xcrun.")
            endif ()
        endif ()
        set(version "${CMAKE_OSX_DEPLOYMENT_TARGET}")
        if (CMAKE_SYSTEM_NAME STREQUAL "Darwin")
            if (version)
                list(APPEND flags -target "${architecture}-apple-macosx${version}")
            elseif (NOT architecture STREQUAL CMAKE_HOST_SYSTEM_PROCESSOR)
                # The other architecture of a Mac, for the version of macOS swiftc builds for.
                execute_process(
                    COMMAND "${PANDAUI_SWIFTC}" -print-target-info
                    OUTPUT_VARIABLE info ERROR_QUIET
                )
                string(JSON triple ERROR_VARIABLE error GET "${info}" target triple)
                string(REGEX REPLACE "^[^-]+-" "${architecture}-" triple "${triple}")
                list(APPEND flags -target "${triple}")
            endif ()
        elseif (CMAKE_SYSTEM_NAME STREQUAL "iOS")
            if (NOT sysroot)
                message(FATAL_ERROR "A Swift module for iOS is built with an SDK of iOS: CMAKE_OSX_SYSROOT names none.")
            endif ()
            if (NOT version)
                # As Xcode does when it is told none: the version of the SDK.
                execute_process(
                    COMMAND xcrun --sdk "${sysroot}" --show-sdk-version
                    OUTPUT_VARIABLE version OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET
                )
            endif ()
            set(simulator "")
            if (sysroot MATCHES "[Ss]imulator")
                set(simulator "-simulator")
            endif ()
            list(APPEND flags -target "${architecture}-apple-ios${version}${simulator}")
        else ()
            message(FATAL_ERROR "A Swift module is built for macOS and iOS of the Apple platforms; this build is for ${CMAKE_SYSTEM_NAME}.")
        endif ()
        if (sysroot)
            list(APPEND flags -sdk "${sysroot}")
        endif ()
    endif ()
    set(${result} "${flags}" PARENT_SCOPE)
endfunction()

# The compiler the modules are built with (PANDAUI_SWIFTC), in its own words: <info> is the JSON it
# describes itself and the platform of the build with. Empty where there is none or none new
# enough, and <why> says which.
function(pandaui_find_swift info why)
    set(${info} "" PARENT_SCOPE)
    find_program(PANDAUI_SWIFTC NAMES swiftc DOC "The Swift compiler the Swift modules are built with")
    if (NOT PANDAUI_SWIFTC)
        set(${why} "no swiftc was found" PARENT_SCOPE)
        return()
    endif ()
    _pandaui_swift_platform(platform)
    execute_process(
        COMMAND "${PANDAUI_SWIFTC}" ${platform} -print-target-info
        OUTPUT_VARIABLE told
        ERROR_VARIABLE error
        RESULT_VARIABLE result
    )
    if (NOT result EQUAL 0)
        set(${why} "${PANDAUI_SWIFTC} -print-target-info failed: ${error}" PARENT_SCOPE)
        return()
    endif ()
    # The modules are written in the Swift of 6.2: what holds an object of the library lets go of
    # it on the main thread (`isolated deinit`). An older compiler would stop in the middle of
    # their sources.
    string(JSON compiler ERROR_VARIABLE unknown GET "${told}" compilerVersion)
    if (compiler MATCHES "Swift version ([0-9]+\\.[0-9]+)" AND CMAKE_MATCH_1 VERSION_LESS 6.2)
        set(${why} "${PANDAUI_SWIFTC} is '${compiler}'" PARENT_SCOPE)
        return()
    endif ()
    set(${info} "${told}" PARENT_SCOPE)
endfunction()

# The compiler, and what a program linked by the C++ compiler needs to link Swift into it: the
# target PandaUISwiftRuntime, which every module made here links.
function(_pandaui_swift_toolchain)
    if (TARGET PandaUISwiftRuntime)
        return()
    endif ()
    pandaui_find_swift(info why)
    if (NOT info)
        message(FATAL_ERROR
            "The Swift modules are built by the swiftc of Swift 6.2 or newer: ${why}. Install one (swift.org, or "
            "Xcode 26 on a Mac) or name the compiler with -DPANDAUI_SWIFTC=<swiftc>.")
    endif ()
    set(directories "")
    string(JSON count LENGTH "${info}" paths runtimeLibraryPaths)
    if (count GREATER 0)
        math(EXPR last "${count} - 1")
        foreach (index RANGE ${last})
            string(JSON directory GET "${info}" paths runtimeLibraryPaths ${index})
            list(APPEND directories "${directory}")
        endforeach ()
    endif ()
    string(JSON resources GET "${info}" paths runtimeResourcePath)
    string(JSON triple GET "${info}" target triple)
    string(REGEX REPLACE "-.*$" "" architecture "${triple}")

    add_library(PandaUISwiftRuntime INTERFACE)
    if (APPLE)
        # The objects of Swift name the libraries of the runtime themselves, and the linker needs
        # only where they are: in the toolchain, and in the SDK the program is linked with (the
        # linker looks for /usr/lib/swift there).
        # Named to the linker itself: a link directory of a target is given to Xcode with a folder
        # of the configuration under it (`…/swift/macosx/Debug`), which is not there.
        foreach (directory IN LISTS directories)
            if (IS_DIRECTORY "${directory}" OR directory STREQUAL "/usr/lib/swift")
                target_link_options(PandaUISwiftRuntime INTERFACE "-L${directory}")
            endif ()
        endforeach ()
    elseif (WIN32)
        # The objects name the libraries of the runtime to the linker of Windows as well: it
        # needs where their import libraries are — the folder of the architecture, in the SDK of
        # Swift. An image that holds Swift registers what it has with the runtime through a
        # start file, which lies with them. The program runs with the libraries of the runtime
        # next to it, or installed on the machine (the redistributable of Swift).
        set(start "")
        set(there "")
        foreach (directory IN LISTS directories "${resources}/windows")
            foreach (folder "${directory}/${architecture}" "${directory}")
                if (IS_DIRECTORY "${folder}")
                    list(APPEND there "${folder}")
                endif ()
                if (NOT start AND EXISTS "${folder}/swiftrt.obj")
                    set(start "${folder}/swiftrt.obj")
                endif ()
            endforeach ()
        endforeach ()
        if (NOT start)
            message(FATAL_ERROR "The Swift runtime of ${PANDAUI_SWIFTC} has no start file (swiftrt.obj) for ${triple} (looked in: ${directories};${resources}/windows).")
        endif ()
        list(REMOVE_DUPLICATES there)
        target_link_directories(PandaUISwiftRuntime INTERFACE ${there})
        target_link_libraries(PandaUISwiftRuntime INTERFACE "${start}")
    else ()
        # Elsewhere (ELF) the objects keep the names of the libraries where only swiftc reads
        # them. So the program is given every library of the runtime, and its linker keeps those
        # it uses; the start file registers what the image has of Swift with the runtime.
        set(start "")
        set(libraries "")
        set(platform_folder "")
        foreach (directory IN LISTS directories)
            if (NOT start AND EXISTS "${directory}/${architecture}/swiftrt.o")
                set(start "${directory}/${architecture}/swiftrt.o")
                get_filename_component(platform_folder "${directory}" NAME)
            endif ()
            file(GLOB found "${directory}/*${CMAKE_SHARED_LIBRARY_SUFFIX}")
            list(SORT found)
            list(APPEND libraries ${found})
        endforeach ()
        if (NOT start OR NOT libraries)
            message(FATAL_ERROR "The Swift runtime of ${PANDAUI_SWIFTC} was not found for ${triple} (looked in: ${directories}).")
        endif ()
        set(shared "${start}" "-Wl,--push-state,--as-needed" ${libraries} "-Wl,--pop-state")

        # A program carries the runtime inside it where the toolchain has the runtime as
        # archives: it then runs on a machine without Swift. A shared library — one a program
        # loads again and again, as an editor does the scripts of a game — takes the shared
        # runtime, which the process has once. The toolchain says what its archives are linked
        # with (static-stdlib-args.lnk, written for swiftc: `-Xlinker` before a word for the linker).
        set(static "")
        set(archives "${resources}_static/${platform_folder}")
        if (EXISTS "${archives}/${architecture}/swiftrt.o" AND EXISTS "${archives}/static-stdlib-args.lnk")
            file(GLOB found "${archives}/*${CMAKE_STATIC_LIBRARY_SUFFIX}")
            list(SORT found)
            file(STRINGS "${archives}/static-stdlib-args.lnk" lines)
            string(REPLACE ";" " " words "${lines}")
            separate_arguments(words UNIX_COMMAND "${words}")
            set(system "")
            set(for_linker OFF)
            foreach (word IN LISTS words)
                if (for_linker)
                    list(APPEND system "-Wl,${word}")
                    set(for_linker OFF)
                elseif (word STREQUAL "-Xlinker")
                    set(for_linker ON)
                elseif (word MATCHES "^-l(.+)$")
                    # A library of the system: the archives of the runtime are all named below.
                    if (NOT EXISTS "${archives}/${CMAKE_STATIC_LIBRARY_PREFIX}${CMAKE_MATCH_1}${CMAKE_STATIC_LIBRARY_SUFFIX}")
                        list(APPEND system "${word}")
                    endif ()
                endif ()
            endforeach ()
            set(static "${archives}/${architecture}/swiftrt.o" "-Wl,--start-group" ${found} "-Wl,--end-group" ${system})
        endif ()
        if (static)
            # Each word by what links it: a program, or something else.
            set(program "$<STREQUAL:$<TARGET_PROPERTY:TYPE>,EXECUTABLE>")
            foreach (word IN LISTS static)
                target_link_libraries(PandaUISwiftRuntime INTERFACE "$<${program}:${word}>")
            endforeach ()
            foreach (word IN LISTS shared)
                target_link_libraries(PandaUISwiftRuntime INTERFACE "$<$<NOT:${program}>:${word}>")
            endforeach ()
        else ()
            target_link_libraries(PandaUISwiftRuntime INTERFACE ${shared})
        endif ()

        # What holds Swift is linked by lld, the linker of Swift there: GNU ld lays such an
        # image out as one segment that is both writable and executable. The toolchain has it.
        get_filename_component(tools "${resources}/../../bin" ABSOLUTE)
        find_program(PANDAUI_SWIFT_LLD NAMES ld.lld HINTS "${tools}" DOC "The lld a program that holds Swift is linked by")
        if (NOT PANDAUI_SWIFT_LLD)
            message(FATAL_ERROR
                "A program that holds Swift is linked by lld here, and none was found (the Swift toolchain has one in "
                "${tools}). Install lld or name it with -DPANDAUI_SWIFT_LLD=<ld.lld>.")
        endif ()
        if (CMAKE_CXX_COMPILER_ID MATCHES "Clang")
            target_link_options(PandaUISwiftRuntime INTERFACE "--ld-path=${PANDAUI_SWIFT_LLD}")
        else ()
            # GCC takes a linker by its kind and looks for it in a folder it is given: one that
            # holds nothing but the linker, as it looks for its other programs there too.
            set(folder "${CMAKE_BINARY_DIR}/swift/linker")
            file(MAKE_DIRECTORY "${folder}")
            file(CREATE_LINK "${PANDAUI_SWIFT_LLD}" "${folder}/ld.lld" SYMBOLIC)
            target_link_options(PandaUISwiftRuntime INTERFACE "-B${folder}" -fuse-ld=lld)
        endif ()
    endif ()
endfunction()

# The arguments every compilation of Swift gets here: the language mode, the platform the build
# is for, the optimization of the configuration.
function(_pandaui_swift_flags result)
    _pandaui_swift_platform(platform)
    set(flags -swift-version 6 -parse-as-library ${platform})
    # One element of the list until the command is written: the two arguments of Debug are split then.
    list(APPEND flags "$<IF:$<CONFIG:Debug>,-Onone$<SEMICOLON>-g,-O>")
    set(${result} "${flags}" PARENT_SCOPE)
endfunction()

# What a language server of Swift (SourceKit-LSP) has to know of the modules built here: how each
# source is compiled, in <build tree>/swift/compile_commands.json. A project names that folder in
# its .sourcekit-lsp/config.json (`compilationDatabase.searchPaths`), and an editor then shows
# the API of the modules while their sources are written. Written when the tree is configured.
function(_pandaui_swift_note_compilation module flags imports sources)
    # The server takes the toolchain of a command from the place of its compiler, and
    # /usr/bin/swiftc of a Mac is in none: it only starts the one of the selected Xcode.
    set(compiler "${PANDAUI_SWIFTC}")
    if (APPLE AND compiler STREQUAL "/usr/bin/swiftc")
        if (NOT DEFINED CACHE{PANDAUI_SWIFT_TOOLCHAIN_COMPILER})
            execute_process(
                COMMAND xcrun --find swiftc
                OUTPUT_VARIABLE found OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET
            )
            set(PANDAUI_SWIFT_TOOLCHAIN_COMPILER "${found}" CACHE INTERNAL "The swiftc /usr/bin/swiftc starts")
        endif ()
        if (PANDAUI_SWIFT_TOOLCHAIN_COMPILER)
            set(compiler "${PANDAUI_SWIFT_TOOLCHAIN_COMPILER}")
        endif ()
    endif ()
    set(arguments "${compiler}" -module-name "${module}")
    foreach (flag IN LISTS flags)
        if (NOT flag MATCHES "^\\$<") # what depends on the configuration is of no use to it
            list(APPEND arguments "${flag}")
        endif ()
    endforeach ()
    # In a tree of several configurations the modules the sources import are those of the first.
    if (CMAKE_CONFIGURATION_TYPES)
        list(GET CMAKE_CONFIGURATION_TYPES 0 configuration)
        string(REPLACE "$<CONFIG>" "${configuration}" imports "${imports}")
    endif ()
    # The server is not told where the SDK of the system is unless the command says it.
    if (APPLE AND NOT "-sdk" IN_LIST arguments)
        if (NOT DEFINED CACHE{PANDAUI_SWIFT_SYSTEM_SDK})
            execute_process(
                COMMAND xcrun --sdk macosx --show-sdk-path
                OUTPUT_VARIABLE system_sdk OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET
            )
            set(PANDAUI_SWIFT_SYSTEM_SDK "${system_sdk}" CACHE INTERNAL "The SDK a language server of Swift is told of")
        endif ()
        if (PANDAUI_SWIFT_SYSTEM_SDK)
            list(APPEND arguments -sdk "${PANDAUI_SWIFT_SYSTEM_SDK}")
        endif ()
    endif ()
    list(APPEND arguments ${imports} ${sources})
    set(written "")
    foreach (argument IN LISTS arguments)
        string(REPLACE "\\" "\\\\" argument "${argument}")
        string(REPLACE "\"" "\\\"" argument "${argument}")
        list(APPEND written "\"${argument}\"")
    endforeach ()
    list(JOIN written ", " written)
    foreach (source IN LISTS sources)
        string(REPLACE "\\" "\\\\" file "${source}")
        string(REPLACE "\"" "\\\"" file "${file}")
        set_property(GLOBAL APPEND PROPERTY PANDAUI_SWIFT_COMPILATIONS
            "  {\"directory\": \"${CMAKE_BINARY_DIR}\", \"file\": \"${file}\", \"arguments\": [${written}]}")
    endforeach ()
    get_property(scheduled GLOBAL PROPERTY PANDAUI_SWIFT_COMPILATIONS_SCHEDULED)
    if (NOT scheduled)
        set_property(GLOBAL PROPERTY PANDAUI_SWIFT_COMPILATIONS_SCHEDULED ON)
        cmake_language(DEFER DIRECTORY "${CMAKE_SOURCE_DIR}" CALL _pandaui_swift_write_compilations)
    endif ()
endfunction()

function(_pandaui_swift_write_compilations)
    get_property(entries GLOBAL PROPERTY PANDAUI_SWIFT_COMPILATIONS)
    list(JOIN entries ",\n" entries)
    set(file "${CMAKE_BINARY_DIR}/swift/compile_commands.json")
    set(text "[\n${entries}\n]\n")
    # Written when it differs: a server that watches the file reads it again only then.
    set(before "")
    if (EXISTS "${file}")
        file(READ "${file}" before)
    endif ()
    if (NOT before STREQUAL text)
        file(WRITE "${file}" "${text}")
    endif ()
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
# <target> is the static library of the module, as an imported library: linking it links the
# library, what the module links and the Swift runtime.
function(pandaui_add_swift_module target)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "MODULE_NAME" "SOURCES;IMPORTS;IMPORT_DIRECTORIES;LINK_LIBRARIES;DEPENDS")
    if (NOT arg_MODULE_NAME OR NOT arg_SOURCES)
        message(FATAL_ERROR "pandaui_add_swift_module(${target}): MODULE_NAME and SOURCES are required")
    endif ()
    _pandaui_swift_toolchain()
    _pandaui_swift_flags(flags)

    # A tree of several configurations (Xcode, Visual Studio) keeps the module of each apart: a
    # module compiled for one is not the module of another.
    set(directory "${CMAKE_CURRENT_BINARY_DIR}/${target}.swift")
    get_property(configurations GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
    if (configurations)
        string(APPEND directory "/$<CONFIG>")
    endif ()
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

    # A tree of makefiles runs a command again when a file it is made of is newer, and not when
    # the command itself is another one: what the compiler is told is a file too. Its words are
    # those of the configuration, and it is written when they change.
    set(arguments "${directory}/arguments.txt")
    file(GENERATE OUTPUT "${arguments}" CONTENT "${flags}\n${imports}\n")

    add_custom_command(
        OUTPUT "${library}" "${module}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${directory}"
        COMMAND "${PANDAUI_SWIFTC}" ${flags}
            -module-name "${arg_MODULE_NAME}"
            -emit-module -emit-module-path "${module}"
            -static -emit-library -o "${library}"
            ${imports}
            ${sources}
        DEPENDS ${sources} ${depends} "${arguments}"
        COMMAND_EXPAND_LISTS
        VERBATIM
        COMMENT "Building the Swift module ${arg_MODULE_NAME}"
    )
    add_custom_target(${target}_swiftmodule DEPENDS "${library}" "${module}")
    _pandaui_swift_note_compilation("${arg_MODULE_NAME}" "${flags}" "${imports}" "${sources}")

    # The library as the build knows one: a static library with what it links. A linker that
    # reads its archives in the order of the line (GNU ld) is then given the module before the
    # libraries its code calls.
    add_library(${target} STATIC IMPORTED GLOBAL)
    add_dependencies(${target} ${target}_swiftmodule)
    if (configurations)
        foreach (configuration IN LISTS CMAKE_CONFIGURATION_TYPES)
            string(TOUPPER "${configuration}" suffix)
            string(REPLACE "$<CONFIG>" "${configuration}" location "${library}")
            set_target_properties(${target} PROPERTIES IMPORTED_LOCATION_${suffix} "${location}")
        endforeach ()
    else ()
        set_target_properties(${target} PROPERTIES IMPORTED_LOCATION "${library}")
    endif ()
    set_target_properties(${target} PROPERTIES
        INTERFACE_LINK_LIBRARIES "${arg_IMPORTS};${arg_LINK_LIBRARIES};PandaUISwiftRuntime"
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
