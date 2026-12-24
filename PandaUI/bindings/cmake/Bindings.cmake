# The steps of the bindings of a library, as CMake functions. PandaUI makes its own bindings with
# them (bindings/CMakeLists.txt); a library that stands on PandaUI and has an API of its own — the
# game API of Panda Engine — makes its own the same way, from its own rules:
#
#   pandaui_bindings_describe(<target> ...)      the description of the API, read from the headers
#   pandaui_bindings_c_library(<target> ...)     the C ABI: the header, the adapter, the library
#
# The generator of a language is the script of its folder (bindings/<language>/generate.py); the
# CMake code that calls it lies in that folder (bindings/swift/Generate.cmake).

include_guard(GLOBAL)

# A check of the bindings, not a feature of a game: which functions of the C ABI a program calls.
# The libraries of the C ABI built with it write the name of every function at its first call, a
# line of the file the environment variable PANDAUI_BINDINGS_TRACE names (c/src/Runtime.cpp.in).
option(PANDAUI_BINDINGS_TRACE "Build the C ABI libraries to write which of their functions a program calls" OFF)

# pandaui_bindings_describe(<target>
#     LIBRARY <name>                    as messages name the library: PandaUI
#     OUTPUT <file>                     the description to write (<name>.api.json)
#     RULES <file>...                   the rules of the library, then those of its parts
#     LIBRARY_DIRECTORIES <dir>...      the include directories its own public headers are in: every
#                                       header there is in the rules, exported or left out
#     INCLUDE_DIRECTORIES <dir>...      where the headers they include are found; generator
#                                       expressions too
#     HEADERS <file>...                 the headers: a change of one describes the API again
#     [IMPORTS <target>...]             the C libraries (pandaui_bindings_c_library) of the libraries
#                                       whose types this API is written with ("imports" of the
#                                       rules): their descriptions are read for those types
#     [READY <file>]                    a ready description: taken as it is, and nothing is read
# )
#
# <target> makes the description. The variable <target>_FILE names it in the scope of the call.
function(pandaui_bindings_describe target)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "LIBRARY;OUTPUT;READY"
        "RULES;LIBRARY_DIRECTORIES;INCLUDE_DIRECTORIES;HEADERS;IMPORTS")
    get_filename_component(bindings "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/.." ABSOLUTE)
    if (arg_READY)
        get_filename_component(file "${arg_READY}" ABSOLUTE BASE_DIR "${CMAKE_BINARY_DIR}")
        if (NOT EXISTS "${file}")
            message(FATAL_ERROR "The ready description of the API of ${arg_LIBRARY} is not there: ${file}")
        endif ()
        add_custom_target(${target})
        set(${target}_FILE "${file}" PARENT_SCOPE)
        return()
    endif ()
    if (NOT arg_OUTPUT OR NOT arg_RULES OR NOT arg_LIBRARY_DIRECTORIES)
        message(FATAL_ERROR
            "pandaui_bindings_describe(${target}): OUTPUT, RULES and LIBRARY_DIRECTORIES are required")
    endif ()
    # The generators are Python scripts that need nothing but the standard library.
    find_package(Python3 3.8 REQUIRED COMPONENTS Interpreter)
    # The compiler of the build may be any; the headers are read by a Clang of the machine, for
    # the machine: the description does not depend on the platform it was made on.
    find_program(PANDAUI_BINDINGS_CLANG
        NAMES clang++ clang++-23 clang++-22 clang++-21 clang++-20 clang++-19 clang++-18 clang++-17
              clang++-16 clang++-15 clang++-14
        DOC "The Clang that reads the headers of a library for the description of its API")
    if (NOT PANDAUI_BINDINGS_CLANG)
        message(FATAL_ERROR
            "The description of the API of ${arg_LIBRARY} is read from its headers by Clang, and no clang++ was "
            "found. Install Clang, name one with -DPANDAUI_BINDINGS_CLANG=<clang++>, or build from a ready "
            "description (${arg_LIBRARY}.api.json).")
    endif ()
    set(rules "")
    foreach (file IN LISTS arg_RULES)
        list(APPEND rules --rules "${file}")
    endforeach ()
    set(library_directories "")
    foreach (directory IN LISTS arg_LIBRARY_DIRECTORIES)
        list(APPEND library_directories --library-directory "${directory}")
    endforeach ()
    set(imports "")
    set(imported "")
    set(importing "")
    foreach (import IN LISTS arg_IMPORTS)
        get_target_property(file ${import} BINDINGS_DESCRIPTION_FILE)
        get_target_property(described_by ${import} BINDINGS_DESCRIBED_BY)
        if (NOT file)
            message(FATAL_ERROR "pandaui_bindings_describe(${target}): ${import} was not made by pandaui_bindings_c_library")
        endif ()
        list(APPEND imports --import "${file}")
        list(APPEND imported "${file}")
        list(APPEND importing ${described_by})
    endforeach ()
    set(directories "$<REMOVE_DUPLICATES:$<FILTER:${arg_INCLUDE_DIRECTORIES},EXCLUDE,^$>>")
    add_custom_command(
        OUTPUT "${arg_OUTPUT}"
        COMMAND Python3::Interpreter "${bindings}/api/extract.py"
            ${rules}
            ${library_directories}
            ${imports}
            --output "${arg_OUTPUT}"
            --clang "${PANDAUI_BINDINGS_CLANG}"
            --std "c++${CMAKE_CXX_STANDARD}"
            "$<$<BOOL:${directories}>:-I$<JOIN:${directories},;-I>>"
        DEPENDS
            "${bindings}/api/extract.py"
            ${arg_RULES}
            ${arg_HEADERS}
            ${imported}
            ${importing}
        COMMAND_EXPAND_LISTS
        VERBATIM
        COMMENT "Describing the API of ${arg_LIBRARY}"
    )
    add_custom_target(${target} DEPENDS "${arg_OUTPUT}")
    if (importing)
        add_dependencies(${target} ${importing})
    endif ()
    set(${target}_FILE "${arg_OUTPUT}" PARENT_SCOPE)
endfunction()

# pandaui_bindings_c_library(<target>            the C module the description names: CPandaUI
#     DESCRIPTION <file>                the description of the API
#     DESCRIBED_BY <target>             what makes it (pandaui_bindings_describe)
#     LIBRARY <target>                  the C++ library the adapter is written over
#     [SHARED]                          a shared library, the C++ library inside it
#     [PROTOCOLS]                       also <target>Protocols.hpp, for sources written by hand
#     [MODULE_HEADERS <file>...]        C headers written by hand that are a part of the module
#     [SOURCES <file>...]               sources written by hand that are a part of the library
#     [IMPORTS <target>...]             the C libraries of the libraries whose types the API is
#                                       written with: the header of this one includes theirs
# )
#
# The header <target>/<target>.h, its module map and the adapter are written by c/generate.py and
# compiled into the library <target>, which links the C++ library — the copy the program uses.
# Its properties say what a generator of a language and a package take from here:
# BINDINGS_DESCRIPTION_FILE (with BINDINGS_DESCRIBED_BY, the target that makes it),
# BINDINGS_MODULE_DIRECTORY (the folder of the header and of the module map), BINDINGS_MODULE_FILES
# (the files in it) and BINDINGS_IMPORT_DIRECTORIES (the folders of the modules of its IMPORTS).
function(pandaui_bindings_c_library target)
    cmake_parse_arguments(PARSE_ARGV 1 arg "SHARED;PROTOCOLS" "DESCRIPTION;DESCRIBED_BY;LIBRARY" "MODULE_HEADERS;SOURCES;IMPORTS")
    get_filename_component(bindings "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/.." ABSOLUTE)
    if (NOT arg_DESCRIPTION OR NOT arg_DESCRIBED_BY OR NOT arg_LIBRARY)
        message(FATAL_ERROR "pandaui_bindings_c_library(${target}): DESCRIPTION, DESCRIBED_BY and LIBRARY are required")
    endif ()
    find_package(Python3 3.8 REQUIRED COMPONENTS Interpreter)

    set(generated "${CMAKE_CURRENT_BINARY_DIR}/generated")
    set(include "${generated}/include")
    set(module "${include}/${target}")
    # There before the first build: a library of another language is an imported target of the
    # build (a Swift module), and CMake asks the include directories of what one links to exist.
    file(MAKE_DIRECTORY "${module}")
    set(header "${module}/${target}.h")
    set(modulemap "${module}/module.modulemap")
    set(source "${generated}/${target}.cpp")
    set(runtime "${generated}/${target}Runtime.cpp" "${generated}/${target}Runtime.hpp")
    set(outputs "${header}" "${modulemap}" "${source}" ${runtime})
    set(options "")
    if (arg_PROTOCOLS)
        list(APPEND options --protocols "${generated}/${target}Protocols.hpp")
        list(APPEND outputs "${generated}/${target}Protocols.hpp")
    endif ()
    # A header written by hand lies next to the generated one: the module map names both.
    set(module_headers "")
    foreach (file IN LISTS arg_MODULE_HEADERS)
        get_filename_component(file "${file}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
        get_filename_component(name "${file}" NAME)
        add_custom_command(
            OUTPUT "${module}/${name}"
            COMMAND "${CMAKE_COMMAND}" -E copy "${file}" "${module}/${name}"
            DEPENDS "${file}"
            VERBATIM
        )
        list(APPEND options --module-header "${name}")
        list(APPEND module_headers "${module}/${name}")
    endforeach ()
    add_custom_command(
        OUTPUT ${outputs}
        COMMAND Python3::Interpreter "${bindings}/c/generate.py"
            --description "${arg_DESCRIPTION}"
            --header "${header}"
            --modulemap "${modulemap}"
            --source "${source}"
            --runtime "${generated}"
            ${options}
        DEPENDS
            "${bindings}/c/generate.py"
            "${bindings}/c/src/Runtime.hpp.in"
            "${bindings}/c/src/Runtime.cpp.in"
            "${arg_DESCRIPTION}"
            ${arg_DESCRIBED_BY}
        VERBATIM
        COMMENT "Writing the C ABI of the library (${target}.h, ${target}.cpp)"
    )

    if (arg_SHARED)
        set(type SHARED)
    else ()
        set(type STATIC)
    endif ()
    add_library(${target} ${type} ${outputs} ${module_headers} ${arg_SOURCES})
    set_target_properties(${target} PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_compile_features(${target} PRIVATE cxx_std_20)
    target_include_directories(${target} PUBLIC "$<BUILD_INTERFACE:${include}>" PRIVATE "${generated}")
    target_link_libraries(${target} PUBLIC ${arg_LIBRARY})
    # The header includes the headers of the libraries it takes types from (<CPandaUI/CPandaUI.h>):
    # they are written before this library is compiled, and found by whatever includes its header.
    set(import_directories "")
    foreach (import IN LISTS arg_IMPORTS)
        get_target_property(import_module ${import} BINDINGS_MODULE_DIRECTORY)
        if (NOT import_module)
            message(FATAL_ERROR "pandaui_bindings_c_library(${target}): ${import} was not made by pandaui_bindings_c_library")
        endif ()
        get_filename_component(import_include "${import_module}" DIRECTORY)
        target_include_directories(${target} PUBLIC "$<BUILD_INTERFACE:${import_include}>")
        add_dependencies(${target} ${import})
        list(APPEND import_directories "${import_module}" "${import_include}")
    endforeach ()
    if (arg_SHARED)
        string(TOUPPER "${target}" upper)
        target_compile_definitions(${target} PUBLIC ${upper}_SHARED PRIVATE ${upper}_BUILD)
    endif ()
    if (PANDAUI_BINDINGS_TRACE)
        target_compile_definitions(${target} PRIVATE PANDAUI_BINDINGS_TRACE)
    endif ()
    set_target_properties(${target} PROPERTIES
        BINDINGS_DESCRIPTION_FILE "${arg_DESCRIPTION}"
        BINDINGS_DESCRIBED_BY "${arg_DESCRIBED_BY}"
        BINDINGS_MODULE_DIRECTORY "${module}"
        BINDINGS_MODULE_FILES "${header};${modulemap};${module_headers}"
        BINDINGS_IMPORT_DIRECTORIES "${import_directories}"
    )
endfunction()
