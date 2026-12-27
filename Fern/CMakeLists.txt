cmake_minimum_required(VERSION 3.22)
project(Fern)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# The folder builds on its own (this folder alone, as in the read-only mirror toyship-studio/Fern)
# and inside the engine alike: alone it brings its examples and its smoke tests, inside the engine
# the desktop build adds the smoke tests.
option(FERN_BUILD_EXAMPLES "Build the Fern examples (Examples/)" ${PROJECT_IS_TOP_LEVEL})
option(FERN_BUILD_SMOKE "Build the Fern smoke tests (Smoke/)" ${PROJECT_IS_TOP_LEVEL})

# The system Fern is built for, found here: the folder asks nothing of the engine's CMake.
if (WIN32)
    set(FERN_PLATFORM "Windows")
elseif (CMAKE_SYSTEM_NAME STREQUAL "iOS" OR IOS)
    set(FERN_PLATFORM "iOS")
elseif (APPLE)
    set(FERN_PLATFORM "macOS")
elseif (CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(FERN_PLATFORM "Linux")
else ()
    message(FATAL_ERROR "Fern has no window system for ${CMAKE_SYSTEM_NAME}")
endif ()
set(FERN_DESKTOP ON)
if (FERN_PLATFORM STREQUAL "iOS")
    set(FERN_DESKTOP OFF)
endif ()

# The graphics API a window gives a context of — one for the build (Foundation/GraphicsAPI.hpp).
# Inside the engine the choice is the engine's (PANDA_SHADER_BACKEND); alone it is Fern's own, with
# the same default: the native API of the system.
if (DEFINED PANDA_SHADER_BACKEND)
    set(FERN_GRAPHICS_API "${PANDA_SHADER_BACKEND}")
else ()
    if (FERN_PLATFORM STREQUAL "Windows")
        set(FERN_GRAPHICS_API_DEFAULT "D3D11")
    elseif (FERN_PLATFORM STREQUAL "macOS" OR FERN_PLATFORM STREQUAL "iOS")
        set(FERN_GRAPHICS_API_DEFAULT "Metal")
    else ()
        set(FERN_GRAPHICS_API_DEFAULT "OpenGL")
    endif ()
    set(FERN_GRAPHICS_API "${FERN_GRAPHICS_API_DEFAULT}" CACHE STRING
        "Graphics API of the window contexts: OpenGL (OpenGL ES on iOS), Metal (Apple), D3D11 (Windows)")
    set_property(CACHE FERN_GRAPHICS_API PROPERTY STRINGS OpenGL Metal D3D11)
    if (FERN_GRAPHICS_API STREQUAL "D3D11" AND NOT FERN_PLATFORM STREQUAL "Windows")
        message(FATAL_ERROR "FERN_GRAPHICS_API=D3D11 is only there on Windows")
    endif ()
    if (FERN_GRAPHICS_API STREQUAL "Metal" AND NOT APPLE)
        message(FATAL_ERROR "FERN_GRAPHICS_API=Metal is only there on macOS and iOS")
    endif ()
    if (NOT FERN_GRAPHICS_API MATCHES "^(OpenGL|Metal|D3D11)$")
        message(FATAL_ERROR "Unsupported FERN_GRAPHICS_API='${FERN_GRAPHICS_API}'. Use OpenGL, Metal or D3D11.")
    endif ()
endif ()

# Foundation, the base Fern stands on (the log, threads, the allocator, the platform), is a folder
# of Fern and a library of its own: whoever takes Fern has the target `Foundation` too.
if (NOT TARGET Foundation)
    add_subdirectory(Foundation)
endif ()

# The neighbour library. Inside the engine its target is there already; alone it comes from its
# mirror. PANDA_MIRROR_REF names the branch or the tag of the mirrors to take.
include(FetchContent)
set(PANDA_MIRROR_REF "main" CACHE STRING "Branch or tag of the toyship-studio mirrors a library fetches its neighbours at")
if (NOT TARGET PandaAsync)
    FetchContent_Declare(PandaAsync
        GIT_REPOSITORY https://github.com/toyship-studio/PandaAsync.git
        GIT_TAG ${PANDA_MIRROR_REF}
    )
    FetchContent_MakeAvailable(PandaAsync)
endif ()
if (FERN_PLATFORM STREQUAL "Linux" AND NOT TARGET glfw)
    # The windows of Linux stand on GLFW. X11 is the one built unless asked otherwise
    # (-DGLFW_BUILD_WAYLAND=ON): it needs only the X11 development packages.
    set(GLFW_BUILD_WAYLAND OFF CACHE BOOL "Build support for Wayland")
    set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "Build the GLFW example programs")
    set(GLFW_BUILD_TESTS OFF CACHE BOOL "Build the GLFW test programs")
    set(GLFW_BUILD_DOCS OFF CACHE BOOL "Build the GLFW documentation")
    set(GLFW_INSTALL OFF CACHE BOOL "Generate installation target")
    FetchContent_Declare(glfw
        GIT_REPOSITORY https://github.com/glfw/glfw.git
        GIT_TAG 3.4
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(glfw)
endif ()

file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS src/Fern/*.cpp)
file(GLOB_RECURSE INCLUDE CONFIGURE_DEPENDS src/Fern/*.hpp include/Fern/*.hpp)

# The network layer (context/networking.md): the shared part and the backend of the platform.
file(GLOB NET_SOURCES CONFIGURE_DEPENDS src/Net/*.cpp)
file(GLOB NET_INCLUDE CONFIGURE_DEPENDS src/Net/*.hpp)
list(APPEND SOURCES ${NET_SOURCES})
list(APPEND INCLUDE ${NET_INCLUDE})
if (FERN_PLATFORM STREQUAL "Windows")
    file(GLOB NET_PLATFORM_SOURCES CONFIGURE_DEPENDS src/Net/Windows/*.cpp)
elseif (FERN_PLATFORM STREQUAL "Linux")
    file(GLOB NET_PLATFORM_SOURCES CONFIGURE_DEPENDS src/Net/Linux/*.cpp)
else ()
    file(GLOB NET_PLATFORM_SOURCES CONFIGURE_DEPENDS src/Net/Apple/*.mm)
    # The NSURLSession backend is written for ARC; the rest of Fern keeps manual retain/release.
    set_source_files_properties(${NET_PLATFORM_SOURCES} PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
endif ()
list(APPEND SOURCES ${NET_PLATFORM_SOURCES})

# Files: the writing of a file whole or not at all (Fern/Files/AtomicWrite.hpp, every platform),
# and the file watch (Fern/Files/FileWatcher.hpp) — the shared part with the portable scan, and
# the backend of the platform: ReadDirectoryChangesW, inotify, FSEvents. A phone has no watch.
file(GLOB FILES_SOURCES CONFIGURE_DEPENDS src/Files/*.cpp)
file(GLOB FILES_INCLUDE CONFIGURE_DEPENDS src/Files/*.hpp)
list(APPEND SOURCES ${FILES_SOURCES})
list(APPEND INCLUDE ${FILES_INCLUDE})
set(FILES_PLATFORM_SOURCES "")
if (FERN_PLATFORM STREQUAL "Windows")
    file(GLOB FILES_PLATFORM_SOURCES CONFIGURE_DEPENDS src/Files/Windows/*.cpp)
elseif (FERN_PLATFORM STREQUAL "Linux")
    file(GLOB FILES_PLATFORM_SOURCES CONFIGURE_DEPENDS src/Files/Linux/*.cpp)
elseif (FERN_PLATFORM STREQUAL "macOS")
    file(GLOB FILES_PLATFORM_SOURCES CONFIGURE_DEPENDS src/Files/Apple/*.cpp)
endif ()
list(APPEND SOURCES ${FILES_PLATFORM_SOURCES})

# The window system of the platform.
if (FERN_PLATFORM STREQUAL "Windows")
    set(FERN_SYSTEM_FOLDER src/Platform/System/Win32_System)
elseif (FERN_PLATFORM STREQUAL "Linux")
    set(FERN_SYSTEM_FOLDER src/Platform/System/GLFW_System)
elseif (FERN_PLATFORM STREQUAL "macOS")
    set(FERN_SYSTEM_FOLDER src/Platform/System/OSX_System)
else ()
    set(FERN_SYSTEM_FOLDER src/Platform/System/IOS_System)
endif ()
file(GLOB_RECURSE GLOB_RESULT_INCLUDE CONFIGURE_DEPENDS ${FERN_SYSTEM_FOLDER}/*.hpp ${FERN_SYSTEM_FOLDER}/*.h)
file(GLOB_RECURSE GLOB_RESULT_SOURCES CONFIGURE_DEPENDS ${FERN_SYSTEM_FOLDER}/*.cpp ${FERN_SYSTEM_FOLDER}/*.mm)
list(APPEND INCLUDE ${GLOB_RESULT_INCLUDE})
list(APPEND SOURCES ${GLOB_RESULT_SOURCES})

# Fern target

add_library(Fern STATIC "${SOURCES}" "${INCLUDE}")
# The network layer of Fern is linked into the script library of a game (Bamboo::Net) — a shared
# library — so the objects are position-independent.
set_target_properties(Fern PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_compile_definitions(Fern PUBLIC GL_SILENCE_DEPRECATION)
target_compile_definitions(Fern PUBLIC GLES_SILENCE_DEPRECATION)
# The API of the build goes with the target: what is built on Fern — a renderer, an application —
# reads the same Foundation::ACTIVE_GRAPHICS_API as Fern itself.
if (FERN_GRAPHICS_API STREQUAL "D3D11")
    target_compile_definitions(Fern PUBLIC PANDA_GRAPHICS_D3D11)
elseif (FERN_GRAPHICS_API STREQUAL "Metal")
    target_compile_definitions(Fern PUBLIC PANDA_GRAPHICS_METAL)
endif ()
target_include_directories(Fern PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_include_directories(Fern PUBLIC ${PROJECT_SOURCE_DIR}/include)

if (FERN_PLATFORM STREQUAL "Windows")
    # Native Win32 backend: WGL needs opengl32, the D3D11 context needs d3d11+dxgi.
    target_link_libraries(Fern PUBLIC opengl32 d3d11 dxgi shell32) # shell32: the files dropped from the Explorer
elseif (FERN_PLATFORM STREQUAL "Linux")
    # Dependencies - GLFW, only for Linux
    target_link_libraries(Fern PUBLIC glfw)
elseif (FERN_PLATFORM STREQUAL "macOS")
    find_library(COCOA Cocoa)
    find_library(IOKIT IOKit)
    find_library(OPENGL OpenGL)
    find_library(COREFOUNDATION CoreFoundation)
    find_library(METAL_LIBRARY Metal)
    find_library(QUARTZ_CORE QuartzCore)
    find_library(CORESERVICES CoreServices) # FSEvents: the file watch
    target_link_libraries(Fern PUBLIC
        ${COCOA} ${IOKIT} ${OPENGL} ${COREFOUNDATION} ${METAL_LIBRARY} ${QUARTZ_CORE} ${CORESERVICES}
    )
else ()
    # Locate system libraries on iOS
    find_library(UIKIT UIKit)
    find_library(OPENGLES OpenGLES)
    find_library(METAL_LIBRARY Metal)
    find_library(METALKIT_LIBRARY MetalKit)
    find_library(QUARTZ_CORE QuartzCore)
    find_library(FOUNDATION Foundation)
    find_library(MOBILECORESERVICES MobileCoreServices)
    find_library(CFNETWORK CFNetwork)
    find_library(SYSTEMCONFIGURATION SystemConfiguration)

    target_link_libraries(Fern PUBLIC
        ${UIKIT} ${METAL_LIBRARY} ${METALKIT_LIBRARY} ${FOUNDATION} ${CFNETWORK} ${SYSTEMCONFIGURATION} ${QUARTZ_CORE} ${OPENGLES}
    )
endif ()

# Dependencies - Foundation, and PandaAsync (the completions of the network layer)
target_link_libraries(Fern PUBLIC Foundation PandaAsync)

# The network stack of the system (context/networking.md, "Decisions"). Apple: NSURLSession of the
# Foundation framework, already linked through Cocoa / Foundation above.
if (FERN_PLATFORM STREQUAL "Windows")
    target_link_libraries(Fern PUBLIC winhttp ws2_32) # ws2_32: the sockets (Fern/Net/Socket.hpp)
elseif (FERN_PLATFORM STREQUAL "Linux")
    find_package(CURL REQUIRED)
    target_link_libraries(Fern PUBLIC CURL::libcurl)
endif ()

# Fern does not depend on Miren: Miren builds on Fern (the graphics context), not the other way
# round, and a mirror of Fern must not fetch Miren. Anything that renders links Miren itself.

# The smoke tests, on a desktop: Files in a folder of its own in the temporary one — the atomic
# write, and the watch with both backends —, and the network layer against a loopback server
# inside the test (context/networking.md).
if (FERN_DESKTOP AND (FERN_BUILD_SMOKE OR DESKTOP))
    add_executable(FernFilesSmoke Smoke/FilesSmoke.cpp)
    target_link_libraries(FernFilesSmoke PRIVATE Fern Foundation)

    add_executable(FernNetSmoke Smoke/NetSmoke.cpp)
    target_link_libraries(FernNetSmoke PRIVATE Fern Foundation PandaAsync)
    if (FERN_PLATFORM STREQUAL "Windows")
        target_link_libraries(FernNetSmoke PRIVATE ws2_32)
    endif ()
endif ()

if (FERN_BUILD_EXAMPLES AND FERN_DESKTOP)
    add_subdirectory(Examples)
endif ()
