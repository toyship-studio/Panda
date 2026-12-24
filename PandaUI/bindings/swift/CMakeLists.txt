# The Swift module of PandaUI: `import PandaUI`. One source is written by generate.py from the
# description of the API, with the runtime it stands on; the others are written by hand
# (Sources/): the conveniences only Swift has.

include("${CMAKE_CURRENT_SOURCE_DIR}/Generate.cmake")

# The sources alone: for a project that compiles Swift by itself (a Swift target of a generator
# that knows the language) and for a package of the library. Compiled as the module `PandaUI`,
# with the folder of the module map of CPandaUI among the import paths, and linked with CPandaUI;
# a target that compiles them depends on this one, which writes the generated sources.
file(GLOB PANDAUI_SWIFT_WRITTEN CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Sources/*.swift")
pandaui_bindings_swift_sources(PandaUISwiftSources
    LIBRARY PandaUI
    DESCRIPTION "${PANDAUI_API_DESCRIPTION_FILE}"
    DESCRIBED_BY PandaUIApiDescription
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated"
    SOURCES ${PANDAUI_SWIFT_WRITTEN}
)

# The module built here by swiftc: the target PandaUISwift, linked into a C++ program with what
# the module links. PandaUISwift.cmake has the function for the sources of an interface.
option(PANDAUI_SWIFT_MODULE "Build the Swift module of PandaUI with swiftc (OFF: its sources only)" ON)
if (PANDAUI_SWIFT_MODULE)
    include("${CMAKE_CURRENT_SOURCE_DIR}/PandaUISwift.cmake")
    get_target_property(sources PandaUISwiftSources BINDINGS_SWIFT_SOURCES)
    get_target_property(module_directory CPandaUI BINDINGS_MODULE_DIRECTORY)
    get_target_property(module_files CPandaUI BINDINGS_MODULE_FILES)
    pandaui_add_swift_module(PandaUISwift
        MODULE_NAME PandaUI
        SOURCES ${sources}
        IMPORT_DIRECTORIES "${module_directory}"
        LINK_LIBRARIES CPandaUI
        DEPENDS CPandaUI ${module_files} PandaUISwiftSources
    )
endif ()
