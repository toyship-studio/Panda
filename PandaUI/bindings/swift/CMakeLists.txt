# The Swift module of PandaUI: `import PandaUI`. One source is written by generate.py from the
# description of the API; the others are written by hand (Sources/): the runtime the generated
# code stands on and the conveniences only Swift has.

set(PANDAUI_SWIFT_GENERATED "${CMAKE_CURRENT_BINARY_DIR}/generated/PandaUI.swift")
add_custom_command(
    OUTPUT "${PANDAUI_SWIFT_GENERATED}"
    COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/generate.py"
        --description "${PANDAUI_API_DESCRIPTION_FILE}"
        --output "${PANDAUI_SWIFT_GENERATED}"
    DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/generate.py"
        "${PANDAUI_API_DESCRIPTION_FILE}"
        PandaUIApiDescription
    VERBATIM
    COMMENT "Writing the Swift module of PandaUI (PandaUI.swift)"
)
file(GLOB PANDAUI_SWIFT_WRITTEN CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Sources/*.swift")
set(PANDAUI_SWIFT_SOURCES "${PANDAUI_SWIFT_GENERATED}" ${PANDAUI_SWIFT_WRITTEN})

# The sources alone: for a project that compiles Swift by itself (a Swift target of a generator
# that knows the language) and for a package of the library. Compiled as the module `PandaUI`,
# with the folder of the module map of CPandaUI among the import paths, and linked with CPandaUI;
# a target that compiles them depends on this one, which writes the generated source.
add_custom_target(PandaUISwiftSources ALL DEPENDS "${PANDAUI_SWIFT_GENERATED}")
set_target_properties(PandaUISwiftSources PROPERTIES PANDAUI_SWIFT_SOURCES "${PANDAUI_SWIFT_SOURCES}")

# The module built here by swiftc: the target PandaUISwift, linked into a C++ program with what
# the module links. PandaUISwift.cmake has the function for the sources of an interface.
option(PANDAUI_SWIFT_MODULE "Build the Swift module of PandaUI with swiftc (OFF: its sources only)" ON)
if (PANDAUI_SWIFT_MODULE)
    include("${CMAKE_CURRENT_SOURCE_DIR}/PandaUISwift.cmake")
    get_target_property(module_directory CPandaUI CPANDAUI_MODULE_DIRECTORY)
    get_target_property(header CPandaUI CPANDAUI_HEADER)
    get_target_property(modulemap CPandaUI CPANDAUI_MODULEMAP)
    pandaui_add_swift_module(PandaUISwift
        MODULE_NAME PandaUI
        SOURCES ${PANDAUI_SWIFT_SOURCES}
        IMPORT_DIRECTORIES "${module_directory}"
        LINK_LIBRARIES CPandaUI
        DEPENDS CPandaUI "${header}" "${modulemap}" PandaUISwiftSources
    )
endif ()
