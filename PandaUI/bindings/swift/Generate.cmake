# The Swift module of a library from the description of its API: the step of a build that makes
# bindings (PandaUI's own, bindings/swift/CMakeLists.txt; those of a library that stands on it).
#
#   pandaui_bindings_swift_sources(<target>
#       LIBRARY <name>                    the library, and the Swift module: PandaUI
#       DESCRIPTION <file>                the description of the API
#       DESCRIBED_BY <target>             what makes it
#       OUTPUT_DIRECTORY <dir>            where the generated sources are written
#       [SOURCES <file.swift>...]         the sources of the module written by hand
#   )
#
# <target> writes <name>.swift and <name>Runtime.swift; its property BINDINGS_SWIFT_SOURCES lists
# the sources of the module — the generated ones and those written by hand. They are compiled as
# the module <name>, with the folder of the module map of the C ABI among the import paths, and
# linked with the library of the C ABI. A source has a name no other module has: the objects of
# several modules lie in one archive, and a debugger knows them by their names.

include_guard(GLOBAL)

function(pandaui_bindings_swift_sources target)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "LIBRARY;DESCRIPTION;DESCRIBED_BY;OUTPUT_DIRECTORY" "SOURCES")
    if (NOT arg_LIBRARY OR NOT arg_DESCRIPTION OR NOT arg_DESCRIBED_BY OR NOT arg_OUTPUT_DIRECTORY)
        message(FATAL_ERROR "pandaui_bindings_swift_sources(${target}): LIBRARY, DESCRIPTION, DESCRIBED_BY and OUTPUT_DIRECTORY are required")
    endif ()
    find_package(Python3 3.8 REQUIRED COMPONENTS Interpreter)
    set(module "${arg_OUTPUT_DIRECTORY}/${arg_LIBRARY}.swift")
    set(runtime "${arg_OUTPUT_DIRECTORY}/${arg_LIBRARY}Runtime.swift")
    add_custom_command(
        OUTPUT "${module}" "${runtime}"
        COMMAND Python3::Interpreter "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/generate.py"
            --description "${arg_DESCRIPTION}"
            --output "${module}"
            --runtime "${runtime}"
        DEPENDS
            "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/generate.py"
            "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/Runtime.swift.in"
            "${arg_DESCRIPTION}"
            ${arg_DESCRIBED_BY}
        VERBATIM
        COMMENT "Writing the Swift module of ${arg_LIBRARY}"
    )
    set(sources "${module}" "${runtime}")
    foreach (source IN LISTS arg_SOURCES)
        get_filename_component(source "${source}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
        list(APPEND sources "${source}")
    endforeach ()
    add_custom_target(${target} ALL DEPENDS "${module}" "${runtime}")
    set_target_properties(${target} PROPERTIES BINDINGS_SWIFT_SOURCES "${sources}")
endfunction()
