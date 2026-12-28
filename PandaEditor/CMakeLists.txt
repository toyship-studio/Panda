project(PandaEditor)

set(CMAKE_CXX_STANDARD 20)
set(EDITOR_VENDOR_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/Vendor)

file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS
        src/*.cpp
        )

file(GLOB_RECURSE INCLUDE CONFIGURE_DEPENDS
        src/*.h
        src/*.hpp
        )

# CONFIGURE_DEPENDS: a new resource folder gets into the bundle without a reconfigure.
file(GLOB RESOURCE_FOLDERS CONFIGURE_DEPENDS
        resources/*
        ${PANDA_DIRECTORY}/resources/*
        )

if (DESKTOP)
    if (NOT PANDA_SHADER_BACKEND STREQUAL "OpenGL" AND NOT PANDA_SHADER_BACKEND STREQUAL "D3D11" AND NOT PANDA_SHADER_BACKEND STREQUAL "Metal")
        message(FATAL_ERROR "PandaEditor supports PANDA_SHADER_BACKEND=OpenGL, D3D11 or Metal.")
    endif ()
    list(APPEND RESOURCE_FOLDERS ${PANDA_ENGINE_GENERATED_RESOURCE_FOLDERS})
    list(APPEND RESOURCE_FOLDERS ${PANDA_EDITOR_GENERATED_RESOURCE_FOLDERS})
    # The resources of the modules (cmake/modules.cmake): the folders of their engine parts and of
    # their editor parts, each as Resources/<folder>.
    foreach (_KIND DATA SHADER EDITOR)
        get_property(_FOLDERS GLOBAL PROPERTY PANDA_MODULE_${_KIND}_RESOURCE_FOLDERS)
        list(APPEND RESOURCE_FOLDERS ${_FOLDERS})
    endforeach ()
else()
    message(FATAL_ERROR "Only desktop platform supported for editor")
endif()

# The PandaUI gallery (Help → UI Gallery, PandaUI/examples/gallery): its images come along as
# Resources/panda-ui-gallery.
get_target_property(PANDA_UI_GALLERY_RESOURCE_FOLDER PandaUIGallery PANDAUI_GALLERY_RESOURCE_FOLDER)
list(APPEND RESOURCE_FOLDERS "${PANDA_UI_GALLERY_RESOURCE_FOLDER}")

list(FILTER RESOURCE_FOLDERS EXCLUDE REGEX "\\.DS_Store")

# The license and the third-party notices ship inside the bundle (scripts/third_party_notices.py).
list(APPEND RESOURCE_FOLDERS "${PANDA_ROOT_DIRECTORY}/LICENSE.txt" "${PANDA_ROOT_DIRECTORY}/THIRD_PARTY_NOTICES.txt")

# Application icon: the ready-made .icns is copied into Contents/Resources (see
# CFBundleIconFile in Info.plist); Windows takes the .ico through the .rc in the sources.
# Regeneration from native/AppIcon-1024.png: scripts/make_app_icons.sh
if (PLATFORM_MACOS)
    list(APPEND RESOURCE_FOLDERS "${PROJECT_SOURCE_DIR}/native/OSX/PandaEditor.icns")
elseif (PLATFORM_WIN32)
    list(APPEND SOURCES "${PROJECT_SOURCE_DIR}/native/Windows/PandaEditor.rc")
endif ()

set(PANDA_EDITOR_RESOURCE_TARGET_DEPENDS ${PANDA_SHADER_BAKE_TARGET})
set(PANDA_EDITOR_GENERATED_TOOLS_DIR "${CMAKE_CURRENT_BINARY_DIR}/GeneratedResources/Tools")
set(PANDA_EDITOR_HAS_BUNDLED_TOOLS FALSE)
if (PANDA_BUNDLED_CMAKE_AVAILABLE)
    panda_add_bundled_cmake_copy_target(PandaEditorBundledCMake "${PANDA_EDITOR_GENERATED_TOOLS_DIR}")
    list(APPEND PANDA_EDITOR_RESOURCE_TARGET_DEPENDS PandaEditorBundledCMake)
    set(PANDA_EDITOR_HAS_BUNDLED_TOOLS TRUE)
endif()
# slangc — the compiler of user shaders: with it the editor is self-sufficient (no Vulkan SDK/PATH).
if (PANDA_BUNDLED_SLANG_AVAILABLE)
    panda_add_bundled_slang_copy_target(PandaEditorBundledSlang "${PANDA_EDITOR_GENERATED_TOOLS_DIR}")
    list(APPEND PANDA_EDITOR_RESOURCE_TARGET_DEPENDS PandaEditorBundledSlang)
    set(PANDA_EDITOR_HAS_BUNDLED_TOOLS TRUE)
endif()
# Windows: the update helper finishes an update after the editor exited (App/EditorUpdater.cpp).
# It ships in Tools/ next to the other bundled tools, so it is built into the generated Tools folder.
if (PLATFORM_WIN32)
    add_executable(PandaUpdateHelper WIN32 UpdateHelper/PandaUpdateHelper.cpp)
    target_link_libraries(PandaUpdateHelper PRIVATE shell32)
    set_target_properties(PandaUpdateHelper PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PANDA_EDITOR_GENERATED_TOOLS_DIR}")
    foreach (OUTPUTCONFIG ${CMAKE_CONFIGURATION_TYPES})
        string(TOUPPER ${OUTPUTCONFIG} OUTPUTCONFIG)
        set_target_properties(PandaUpdateHelper PROPERTIES RUNTIME_OUTPUT_DIRECTORY_${OUTPUTCONFIG} "${PANDA_EDITOR_GENERATED_TOOLS_DIR}")
    endforeach ()
    list(APPEND PANDA_EDITOR_RESOURCE_TARGET_DEPENDS PandaUpdateHelper)
    set(PANDA_EDITOR_HAS_BUNDLED_TOOLS TRUE)
endif ()
if (PANDA_EDITOR_HAS_BUNDLED_TOOLS)
    list(APPEND RESOURCE_FOLDERS "${PANDA_EDITOR_GENERATED_TOOLS_DIR}")
endif()

# Native modal dialogs (NSAlert) — macOS only; the build already compiles .mm (Fern) and links Cocoa.
if (APPLE)
    list(APPEND SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src/Project/System/SystemToolsDialog.mm)
    list(APPEND SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src/Project/System/SystemColorSampler.mm)
endif()

# ---- The editor parts of the modules (context/plugins.md): the table of their entry points, which
# the editor calls for the modules a project has enabled (ProjectModules). Their engine parts and
# their names are in the library PandaModules, the same in the editor and in a game.
get_property(PANDA_MODULE_EDITOR_TARGETS GLOBAL PROPERTY PANDA_MODULE_EDITOR_TARGETS)
get_property(PANDA_MODULE_EDITOR_DECLARATIONS GLOBAL PROPERTY PANDA_MODULE_EDITOR_DECLARATIONS)
get_property(PANDA_MODULE_EDITOR_ROWS GLOBAL PROPERTY PANDA_MODULE_EDITOR_ROWS)
set(PANDA_EDITOR_MODULES_SOURCE "${CMAKE_CURRENT_BINARY_DIR}/PandaEditorModules.cpp")
file(CONFIGURE OUTPUT "${PANDA_EDITOR_MODULES_SOURCE}" CONTENT
"// Written by PandaEditor/CMakeLists.txt: the editor parts of the modules of this build.
#include \"Project/Modules/ProjectModules.hpp\"

${PANDA_MODULE_EDITOR_DECLARATIONS}
namespace Panda {

const std::vector<ModuleEditorPart> &moduleEditorParts() {
    static const std::vector<ModuleEditorPart> parts = {
${PANDA_MODULE_EDITOR_ROWS}    };
    return parts;
}

} // namespace Panda
" @ONLY)
list(APPEND SOURCES ${PANDA_EDITOR_MODULES_SOURCE})

# PandaEditor target

add_app(
    PandaEditor
    "${SOURCES}"
    "${INCLUDE}"
    "${RESOURCE_FOLDERS}"
    RESOURCE_TARGET_DEPENDS
    ${PANDA_EDITOR_RESOURCE_TARGET_DEPENDS}
)

target_include_directories(PandaEditor PRIVATE ${PROJECT_SOURCE_DIR}/src)

if (MSVC)
    target_compile_options(PandaEditor PRIVATE /FS)
endif()

# set output directories for all builds (Debug, Release, etc.)
foreach( OUTPUTCONFIG ${CMAKE_CONFIGURATION_TYPES} )
    string( TOUPPER ${OUTPUTCONFIG} OUTPUTCONFIG )
    set_target_properties(PandaEditor
        PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY_${OUTPUTCONFIG} ${BIN_DIRECTORY}
    )
endforeach( OUTPUTCONFIG CMAKE_CONFIGURATION_TYPES )

set_target_properties(PandaEditor
    PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${BIN_DIRECTORY}
)

set_target_properties(PandaEditor
    PROPERTIES 
    VS_DEBUGGER_WORKING_DIRECTORY ${BIN_DIRECTORY}
)

# Dependencies - Panda + PandaEditorKit (the editor layer) + the modules, their engine and editor parts.
target_link_libraries(PandaEditor Panda PandaEditorKit PandaModules ${PANDA_MODULE_EDITOR_TARGETS})

# Dependencies - PandaAsync
target_link_libraries(PandaEditor PandaAsync)

# Dependencies - PandaUI and its gallery (the UI Gallery tab)
target_link_libraries(PandaEditor PandaUI PandaUIGallery)

# Dependencies - Miren
target_link_libraries(PandaEditor Miren)

# Dependencies - MirenTools
target_link_libraries(PandaEditor MirenTools)

# Dependencies - nfd (Vendor/nfd, added by the root)
target_link_libraries(PandaEditor nfd)

# Dependencies - miniz (Vendor/miniz, added by the root): zip archives (Project/System/ZipArchive)
target_link_libraries(PandaEditor miniz)

# Dependencies - bc7enc: the texture cook compresses with it (Project/Import/TextureCompressor)
target_link_libraries(PandaEditor bc7enc)

if (PLATFORM_LINUX)
    # The blocking save changes dialog uses GTK3 independently of the nfd backend (GTK or portal).
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(PANDA_EDITOR_GTK3 REQUIRED IMPORTED_TARGET gtk+-3.0)
    target_link_libraries(PandaEditor PkgConfig::PANDA_EDITOR_GTK3)
endif ()

if (PLATFORM_WIN32)
    # D3D11 shader reflection for the material inspector (D3D11ShaderReflection.cpp)
    target_link_libraries(PandaEditor d3dcompiler)
endif ()

# The editor-side API of the engine (PND_EDITOR) is the option PANDA_EDITOR_API of the root, carried
# by the Panda target to everything that links it; the editor cannot be built without it.
if (NOT PANDA_EDITOR_API)
    message(FATAL_ERROR "PandaEditor needs PANDA_EDITOR_API=ON: the editor-side API of the engine libraries.")
endif ()

# AppKit/Cocoa for native NSAlert dialogs (SystemToolsDialog.mm)
if (APPLE)
    find_library(COCOA_LIBRARY Cocoa)
    target_link_libraries(PandaEditor ${COCOA_LIBRARY})
endif()

# ---- macOS: the existing PandaSDK into the bundle, without building it ----
# The canonical package in bin/PandaSDK is built only by the explicit SDK scripts. A regular
# editor build syncs the ready package if it exists, but does not run
# PandaSDKPackage. tools/ are not copied: the editor takes the tools
# from its own Contents/Resources/Tools.
if (PLATFORM_MACOS)
    set(PANDA_EDITOR_EMBEDDED_SDK_DIR "$<TARGET_BUNDLE_CONTENT_DIR:PandaEditor>/Resources/PandaSDK")
    set(PANDA_EDITOR_SDK_PACKAGE_DIR "${BIN_DIRECTORY}/PandaSDK")
    add_custom_target(PandaEditorEmbedSdk ALL
        COMMAND ${CMAKE_COMMAND}
            "-DPANDA_SDK_SOURCE=${PANDA_EDITOR_SDK_PACKAGE_DIR}"
            "-DPANDA_SDK_DESTINATION=${PANDA_EDITOR_EMBEDDED_SDK_DIR}"
            -P "${PANDA_ROOT_DIRECTORY}/cmake/sync_panda_sdk.cmake"
        COMMENT "Syncing existing PandaSDK into PandaEditor.app"
        VERBATIM
    )
    add_dependencies(PandaEditorEmbedSdk PandaEditor)
endif ()
