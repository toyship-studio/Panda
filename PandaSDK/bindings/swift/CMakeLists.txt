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
# A package manager of Swift knows two local packages by the names of their folders, and a project
# may lie in one called `swift`: this one has a name nobody gives to a game.
panda_sdk_package(DESTINATION bindings/swift-panda FILES
    "${CMAKE_CURRENT_SOURCE_DIR}/package/Package.swift"
    "${CMAKE_CURRENT_SOURCE_DIR}/package/give_scripts_to_editor.sh" # a step of the Xcode project of a game
)
foreach (target ListScripts ListScriptsTool) # the plugin that finds the scripts of a project
    file(GLOB sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/package/${target}/*.swift")
    panda_sdk_package(DESTINATION bindings/swift-panda/${target} FILES ${sources})
endforeach ()
panda_sdk_package(DESTINATION bindings/swift-panda/Bamboo FILES ${bamboo_sources} DEPENDS BambooSwiftSources ${built})
panda_sdk_package(DESTINATION bindings/swift-panda/PandaUI FILES ${pandaui_sources} DEPENDS PandaUISwiftSources)
# A C module of a package is a target with its headers and a module map in include/, and a source
# with something in it: SwiftPM and Xcode archive an object of every target of a library.
function(_package_c_module module headers)
    cmake_parse_arguments(PARSE_ARGV 2 arg "" "SOURCE" "DEPENDS")
    set(names "")
    foreach (header IN LISTS headers)
        get_filename_component(name "${header}" NAME)
        string(APPEND names "    header \"${module}/${name}\"\n")
    endforeach ()
    set(written "${CMAKE_CURRENT_BINARY_DIR}/package/${module}")
    file(CONFIGURE OUTPUT "${written}/module.modulemap" CONTENT "module ${module} {\n${names}    export *\n}\n")
    if (NOT arg_SOURCE)
        set(arg_SOURCE "${written}/${module}.c")
        file(CONFIGURE OUTPUT "${arg_SOURCE}" CONTENT
            "// The functions of the module are in a library of the PandaSDK.\nconst char ${module}Module = 0;\n")
    endif ()
    panda_sdk_package(DESTINATION bindings/swift-panda/${module} FILES "${arg_SOURCE}")
    panda_sdk_package(DESTINATION bindings/swift-panda/${module}/include FILES "${written}/module.modulemap")
    panda_sdk_package(DESTINATION bindings/swift-panda/${module}/include/${module} FILES ${headers} DEPENDS ${arg_DEPENDS})
endfunction()
foreach (library CPandaUI CBamboo)
    get_target_property(${library}_headers ${library} BINDINGS_MODULE_FILES)
    list(FILTER ${library}_headers INCLUDE REGEX "\\.h$")
endforeach ()
_package_c_module(CPandaUI "${CPandaUI_headers}" DEPENDS CPandaUI)
_package_c_module(CBamboo "${CBamboo_headers}" DEPENDS CBamboo SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/package/CBamboo.c")
_package_c_module(PandaRuntime "${PANDA_ROOT_DIRECTORY}/PandaRuntime/include/PandaRuntime/PandaRuntime.h")
