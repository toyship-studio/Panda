cmake_minimum_required(VERSION 3.22)

set(CMAKE_CXX_STANDARD 20)

# The oldest macOS the editor, the SDK and exported games run on: the package of the SDK records
# the value its libraries are built with and gives it to a game built with them
# (PandaSDK/CMakeLists.txt, PandaSDK/cmake/PandaSDK.cmake). It has to be known before project(); an
# explicit -DCMAKE_OSX_DEPLOYMENT_TARGET wins, iOS builds pass their own (scripts/build_panda_sdk*.sh),
# and a parent project that builds the engine decides for itself.
if (CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR AND NOT CMAKE_SYSTEM_NAME STREQUAL "iOS"
        AND NOT CMAKE_OSX_DEPLOYMENT_TARGET)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "14.0")
endif ()

project("Panda")

set_property(GLOBAL PROPERTY RULE_LAUNCH_COMPILE "${CMAKE_COMMAND} -E time")

# The sources are UTF-8. MSVC would read them in the code page of the machine and write the text of
# a literal in it; the package of the SDK says the same to a project (PandaSDK/cmake/PandaSDK.cmake).
if (MSVC)
    add_compile_options($<$<COMPILE_LANGUAGE:C,CXX>:/utf-8>)
endif ()
# The libraries of the engine name each other, so a link line has some of them twice. The linker of
# Xcode 15 and newer needs no library twice and says so at every link: it is asked not to, here and
# for a game (the same file of the SDK). Nor is an object without symbols — a source of another
# platform — a thing to say.
if (APPLE AND CMAKE_CXX_COMPILER_ID STREQUAL "AppleClang" AND CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 15)
    add_link_options("LINKER:-no_warn_duplicate_libraries")
    set(CMAKE_XCODE_ATTRIBUTE_OTHER_LIBTOOLFLAGS "-no_warning_for_no_symbols")
endif ()

set(FOUNDATION_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/Fern/Foundation)
set(PANDA_ASYNC_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/PandaAsync)
set(FERN_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/Fern)
set(MIREN_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/Miren)
set(PANDA_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/Panda)
set(PANDA_MODULES_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/Modules)
set(PANDA_UI_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/PandaUI)
set(VENDOR_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/Vendor)
# The engine root for the CMake of the libraries and the applications. CMAKE_SOURCE_DIR is not it
# when an application builds the engine as a subproject (add_subdirectory of a checkout); such a
# host sets BIN_DIRECTORY and PANDA_APP_SHADER_ROOTS (cmake/shader_bake.cmake) before it.
set(PANDA_ROOT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" CACHE INTERNAL "The Panda engine source tree")
# -DBIN_DIRECTORY=... keeps a second build (CI without modules) apart. Scripts read the
# same absolute output directory from CMakeCache rather than assuming the shared bin/.
set(BIN_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/bin" CACHE PATH "Application and SDK output directory")
get_filename_component(BIN_DIRECTORY "${BIN_DIRECTORY}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
set(BIN_DIRECTORY "${BIN_DIRECTORY}" CACHE PATH "Application and SDK output directory" FORCE)

# The engine version is ENGINE_VERSION in Panda/include/Panda/Base/Version.hpp, edited by hand on a
# release; the build reads it for the bundles and the release manifest. The build number and the
# commit come from the release workflow (-DPANDA_BUILD_NUMBER=<run number>,
# -DPANDA_BUILD_COMMIT=<sha>) and reach the code as ENGINE_BUILD_NUMBER and ENGINE_BUILD_COMMIT;
# a local build is number 0 without a commit (context/infrastructure.md).
set(PANDA_VERSION_HEADER "${PANDA_DIRECTORY}/include/Panda/Base/Version.hpp")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${PANDA_VERSION_HEADER}")
file(STRINGS "${PANDA_VERSION_HEADER}" _PANDA_VERSION_LINE REGEX "ENGINE_VERSION = \"")
string(REGEX REPLACE ".*\"([^\"]+)\".*" "\\1" PANDA_VERSION "${_PANDA_VERSION_LINE}")
if (NOT PANDA_VERSION MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+$")
    message(FATAL_ERROR "ENGINE_VERSION was not read from ${PANDA_VERSION_HEADER}: '${PANDA_VERSION}'")
endif ()
set(PANDA_BUILD_NUMBER 0 CACHE STRING "Build number of a release workflow run; 0 for a local build")
set(PANDA_BUILD_COMMIT "" CACHE STRING "Commit the release workflow built; empty for a local build")
set(PANDA_RELEASE_CHANNEL "" CACHE STRING "Release channel of a release workflow run (preview, stable); empty for a local build")
if (NOT PANDA_BUILD_NUMBER MATCHES "^[0-9]+$")
    message(FATAL_ERROR "PANDA_BUILD_NUMBER must be a non-negative integer: '${PANDA_BUILD_NUMBER}'")
endif ()
message(STATUS "Panda ${PANDA_VERSION}, build ${PANDA_BUILD_NUMBER}")

include(cmake/vendor_warnings.cmake)
include(cmake/platform.cmake)
# The editor-side API of the engine libraries (PND_EDITOR: material inputs, asset documents and
# the like, context/architecture.md). The editor and the authoring tools need it; the SDK and the
# games do not: the SDK build scripts switch it off, so a game carries no editor code on any
# platform. Panda/CMakeLists.txt applies it; the editor is configured only with it on.
option(PANDA_EDITOR_API "Compile the engine libraries with the editor-side API (PND_EDITOR)" ${DESKTOP})
# The editor is built when the engine tree is the top-level project, on the desktop, with the
# editor-side API (the SDK trees build the engine without it); with it come the editor layer for
# the editor parts of modules and the PandaUI gallery the editor shows (Help → UI Gallery).
set(PANDA_BUILD_EDITOR OFF)
if (DESKTOP AND PANDA_EDITOR_API AND PROJECT_IS_TOP_LEVEL)
    set(PANDA_BUILD_EDITOR ON)
endif ()
set(PANDAUI_BUILD_GALLERY ${PANDA_BUILD_EDITOR}) # a normal variable: the option() of PandaUI yields to it (CMP0077)
# The backend of PandaUI on Fern and Miren (PandaUI/backends/fern-miren): the engine, the editor
# and every application built on the engine draw their UI with it.
set(PANDAUI_BUILD_FERN_MIREN ON)
# The languages a game project is written in besides C++ (context/bindings.md): a list of the
# folders of PandaSDK/languages — c, swift, rust, zig — or `all`. The SDK is then packaged with what a
# project in such a language is built from, and an editor that carries that SDK offers the
# language for a new project. Empty, the default: C++ alone, and the build asks for no tool of
# the bindings (Python, Clang). PandaSDK/CMakeLists.txt packages them; here the list is checked
# and PandaUI is told which of its own bindings they stand on.
set(PANDA_SDK_LANGUAGES "" CACHE STRING
    "The languages of game projects the SDK is packaged for besides C++: a list of the folders of PandaSDK/languages (c, swift, rust, zig), or `all`; empty — C++ alone")
set(PANDA_SDK_LANGUAGE_IDS "")
if (PANDA_SDK_LANGUAGES)
    file(GLOB _PANDA_LANGUAGE_FILES "${CMAKE_CURRENT_SOURCE_DIR}/PandaSDK/languages/*/language.json")
    set(_PANDA_LANGUAGES_THERE "")
    foreach (_PANDA_LANGUAGE_FILE IN LISTS _PANDA_LANGUAGE_FILES)
        get_filename_component(_PANDA_LANGUAGE "${_PANDA_LANGUAGE_FILE}" DIRECTORY)
        get_filename_component(_PANDA_LANGUAGE "${_PANDA_LANGUAGE}" NAME)
        if (NOT _PANDA_LANGUAGE STREQUAL "cpp") # always there: it needs nothing of the bindings
            list(APPEND _PANDA_LANGUAGES_THERE "${_PANDA_LANGUAGE}")
        endif ()
    endforeach ()
    if (PANDA_SDK_LANGUAGES STREQUAL "all")
        set(PANDA_SDK_LANGUAGE_IDS ${_PANDA_LANGUAGES_THERE})
    else ()
        set(PANDA_SDK_LANGUAGE_IDS ${PANDA_SDK_LANGUAGES})
        list(REMOVE_DUPLICATES PANDA_SDK_LANGUAGE_IDS)
        list(REMOVE_ITEM PANDA_SDK_LANGUAGE_IDS cpp)
        foreach (_PANDA_LANGUAGE IN LISTS PANDA_SDK_LANGUAGE_IDS)
            if (NOT _PANDA_LANGUAGE IN_LIST _PANDA_LANGUAGES_THERE)
                message(FATAL_ERROR
                    "PANDA_SDK_LANGUAGES: the SDK has no language '${_PANDA_LANGUAGE}' (PandaSDK/languages/${_PANDA_LANGUAGE}). "
                    "There are: ${_PANDA_LANGUAGES_THERE}.")
            endif ()
        endforeach ()
    endif ()
    list(SORT PANDA_SDK_LANGUAGE_IDS)
    # A normal variable: the cache entry of PandaUI yields to it (CMP0126).
    set(PANDAUI_BINDINGS c)
    foreach (_PANDA_LANGUAGE IN LISTS PANDA_SDK_LANGUAGE_IDS)
        if (EXISTS "${PANDA_UI_DIRECTORY}/bindings/${_PANDA_LANGUAGE}/CMakeLists.txt")
            list(APPEND PANDAUI_BINDINGS ${_PANDA_LANGUAGE})
        endif ()
    endforeach ()
    message(STATUS "Languages of the SDK besides C++: ${PANDA_SDK_LANGUAGE_IDS}")
    # The package has the Swift modules as sources: the machine a game is built on compiles them.
    # Compiling them here is a check of what is packaged, made where there is a compiler for it.
    if ("swift" IN_LIST PANDAUI_BINDINGS)
        include("${PANDA_UI_DIRECTORY}/bindings/swift/PandaUISwift.cmake")
        pandaui_find_swift(_PANDA_SWIFT _PANDA_NO_SWIFT)
        if (NOT _PANDA_SWIFT)
            set(PANDAUI_SWIFT_MODULE OFF) # a normal variable: the option() of PandaUI yields to it
            message(STATUS "The Swift modules are packaged and not compiled here (Swift 6.2 or newer): ${_PANDA_NO_SWIFT}")
        endif ()
    endif ()
endif ()
include(cmake/shader_bake.cmake)
include(cmake/bundled_cmake.cmake)
include(cmake/bundled_slang.cmake)

if (PLATFORM_LINUX)
    add_subdirectory(Vendor/glfw)
endif ()
add_subdirectory(Vendor/glm)
add_subdirectory(Vendor/stb_image)
add_subdirectory(Vendor/bc7enc) # BC7: the encoder for the editor's texture cook, the decoder for the engine
add_subdirectory(Vendor/entt)
add_subdirectory(Vendor/yoga)
# Yoga is part of PandaUI's static SDK graph, linked into shared script libraries.
set_target_properties(yogacore PROPERTIES POSITION_INDEPENDENT_CODE ON)
# Yoga turns RTTI off and still throws: its objects then carry hidden copies of the type info of
# std::exception, the linker binds every `catch (const std::exception &)` of the image to them, and
# where type info is compared by address (Apple) an exception of the standard library passes such
# a catch — the editor ended on a shader the conversion refused instead of reporting it.
if (NOT MSVC)
    target_compile_options(yogacore PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-frtti>)
endif ()
add_subdirectory(Vendor/dylib)
add_subdirectory(Vendor/box2d)
add_subdirectory(Vendor/box3d)
add_subdirectory(Vendor/cgltf)
add_subdirectory(Vendor/miniaudio) # the audio backend of the Audio module; packaged into the SDK with the other vendor libraries
add_subdirectory(Vendor/spirv-cross)

if (PLATFORM_LINUX)
    panda_silence_target_warnings(glfw)
endif ()
panda_silence_target_warnings(stb_image)
panda_silence_target_warnings(bc7enc)
panda_silence_target_warnings(bc7decomp)
panda_silence_target_warnings(yogacore)
panda_silence_target_warnings(box2d)
panda_silence_target_warnings(box3d)
# Physics is vendor code: it is built optimized in Debug (the cost of b3CreateHeightField on large
# terrains and of the world step is several times lower; debugging box3d internals is not needed).
if (NOT MSVC)
    target_compile_options(box3d PRIVATE $<$<CONFIG:Debug>:-O2>)
endif ()
panda_silence_target_warnings(cgltf)
panda_silence_target_warnings(miniaudio)

include(cmake/add_app.cmake)

add_subdirectory(PandaAsync)
add_subdirectory(Fern) # with Foundation, a folder of it
add_subdirectory(Rain)
add_subdirectory(Miren)
add_subdirectory(MirenTools)
add_subdirectory(PandaUI)
add_subdirectory(Panda)
if (PANDA_BUILD_EDITOR)
    add_subdirectory(PandaEditorKit) # the editor layer for the editor parts of modules: the editor's alone
endif ()
# Modules (context/plugins.md) are the folders of Modules/ with a module.json: cmake/modules.cmake
# finds them, gives each an option PANDA_MODULE_<FOLDER> (ON) and orders them by the dependencies
# of their manifests; PANDA_MODULES=OFF switches all of them off. PandaModules is the library with
# all of them and their table: a module switched off is unknown to the editor, the runtime and the
# SDK package. CI builds the engine with every module off.
include(cmake/modules.cmake)
panda_scan_modules(PANDA_ENABLED_MODULES "${PANDA_MODULES_DIRECTORY}")
foreach (_PANDA_MODULE IN LISTS PANDA_ENABLED_MODULES)
    add_subdirectory(Modules/${_PANDA_MODULE})
endforeach ()
panda_add_module_table(PandaModules)
add_subdirectory(PandaRuntime)
add_subdirectory(PandaSDK) # with the package of all of it for the games

get_property(PANDA_MODULE_TARGETS GLOBAL PROPERTY PANDA_MODULE_TARGETS)
foreach(PANDA_ENGINE_TARGET
    Foundation
    PandaAsync
    Fern
    Rain
    Miren
    MirenTools
    Panda
    PandaSDK
    PandaUI
    PandaUIFernMiren
    PandaRuntime
    ${PANDA_MODULE_TARGETS}
)
    panda_silence_ios_precision_warnings(${PANDA_ENGINE_TARGET})
endforeach()

if (DESKTOP)
    # Native file dialogs of the desktop applications: the editor and the applications that build
    # the engine as a subproject.
    add_subdirectory(Vendor/nfd)
    set_target_properties(nfd PROPERTIES LINKER_LANGUAGE CXX)
    panda_silence_target_warnings(nfd)
    # zip archives of the editor (the plugin store, the updater on Windows).
    add_subdirectory(Vendor/miniz)
    panda_silence_target_warnings(miniz)
endif ()
# The applications of the engine tree. An application that builds the engine as a subproject
# brings its own and gets none of these (a configured bundle target leaves an empty .app shell in
# BIN_DIRECTORY even when it is never built).
if (DESKTOP AND PROJECT_IS_TOP_LEVEL)
    add_subdirectory(Panda/Smoke)
    if (PANDA_BUILD_EDITOR)
        add_subdirectory(PandaEditor)
    endif ()
endif ()
