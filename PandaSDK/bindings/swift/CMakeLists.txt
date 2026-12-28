# The Swift module of the game API: `import Bamboo`. One source is written by the generator of
# PandaUI/bindings/swift from the description of the API, with the runtime it stands on; the
# others are written by hand (Sources/): what a script and its fields are in Swift.
#
# A compiled Swift module is of one compiler version, so the package carries the sources of the
# modules — of this one and of PandaUI — and a project compiles them with its own compiler
# (languages/swift).

include("${PANDA_UI_DIRECTORY}/bindings/swift/Generate.cmake")

file(GLOB written CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Sources/*.swift")
pandaui_bindings_swift_sources(BambooSwiftSources
    LIBRARY Bamboo
    DESCRIPTION "${BambooApiDescription_FILE}"
    DESCRIBED_BY BambooApiDescription
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated"
    SOURCES ${written}
)
get_target_property(bamboo_sources BambooSwiftSources BINDINGS_SWIFT_SOURCES)
get_target_property(pandaui_sources PandaUISwiftSources BINDINGS_SWIFT_SOURCES)

# Where the tree builds Swift itself (swiftc is there), the modules are built before their
# sources are packaged: a package does not carry Swift sources that do not compile.
set(built "")
if (TARGET PandaUISwift)
    get_target_property(module_directory CBamboo BINDINGS_MODULE_DIRECTORY)
    get_target_property(module_files CBamboo BINDINGS_MODULE_FILES)
    get_target_property(import_directories CBamboo BINDINGS_IMPORT_DIRECTORIES)
    # The game API names types of the interface: the module imports the module PandaUI, and the
    # header of its C ABI includes the one of PandaUI's.
    pandaui_add_swift_module(BambooSwift
        MODULE_NAME Bamboo
        SOURCES ${bamboo_sources}
        IMPORTS PandaUISwift
        IMPORT_DIRECTORIES "${module_directory}" ${import_directories}
        LINK_LIBRARIES CBamboo
        DEPENDS CBamboo ${module_files} BambooSwiftSources
    )
    set(built PandaUISwift_swiftmodule BambooSwift_swiftmodule)
endif ()

# The engine as a Swift package (package/Package.swift): what a project written in Swift depends on.
panda_sdk_package(DESTINATION bindings/swift FILES "${CMAKE_CURRENT_SOURCE_DIR}/package/Package.swift")
foreach (target ListScripts ListScriptsTool) # the plugin that finds the scripts of a project
    file(GLOB sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/package/${target}/*.swift")
    panda_sdk_package(DESTINATION bindings/swift/${target} FILES ${sources})
endforeach ()
panda_sdk_package(DESTINATION bindings/swift/Bamboo FILES ${bamboo_sources} DEPENDS BambooSwiftSources ${built})
panda_sdk_package(DESTINATION bindings/swift/PandaUI FILES ${pandaui_sources} DEPENDS PandaUISwiftSources)
# A C module of a package is a target with its headers and a module map in include/, and a source
# with something in it: SwiftPM and Xcode archive an object of every target of a library.
foreach (library CPandaUI CBamboo)
    get_target_property(headers ${library} BINDINGS_MODULE_FILES)
    list(FILTER headers INCLUDE REGEX "\\.h$")
    set(names "")
    foreach (header IN LISTS headers)
        get_filename_component(name "${header}" NAME)
        string(APPEND names "    header \"${library}/${name}\"\n")
    endforeach ()
    set(written "${CMAKE_CURRENT_BINARY_DIR}/package/${library}")
    file(CONFIGURE OUTPUT "${written}/module.modulemap" CONTENT "module ${library} {\n${names}    export *\n}\n")
    file(CONFIGURE OUTPUT "${written}/${library}.c" CONTENT "// The functions of the module are in the libraries of the PandaSDK.\nconst char ${library}Module = 0;\n")
    panda_sdk_package(DESTINATION bindings/swift/${library} FILES "${written}/${library}.c")
    panda_sdk_package(DESTINATION bindings/swift/${library}/include FILES "${written}/module.modulemap")
    panda_sdk_package(DESTINATION bindings/swift/${library}/include/${library} FILES ${headers} DEPENDS ${library})
endforeach ()
# What a program linked by the C++ compiler needs to hold Swift, next to the functions of the language.
panda_sdk_package(DESTINATION languages/swift FILES "${PANDA_UI_DIRECTORY}/bindings/swift/PandaUISwift.cmake")
