# PandaUI on GLFW and OpenGL 3.3 (context/pandaui.md, "Backends"): a renderer of PandaUI draw lists
# and an application — windows, events, cursors, the clipboard, fonts, the loop. Renderer.hpp is
# usable alone by a program that owns its windows and its OpenGL context.

include(FetchContent)
if (NOT TARGET glfw)
    # The window system of X11 is the one built on Linux unless asked otherwise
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
if (NOT TARGET glad)
    add_subdirectory(Vendor/glad)
endif ()

add_library(PandaUIGlfwOpenGL STATIC
    src/Application.cpp
    src/Renderer.cpp
    include/PandaUIGlfwOpenGL/Application.hpp
    include/PandaUIGlfwOpenGL/Renderer.hpp
)
set_target_properties(PandaUIGlfwOpenGL PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_include_directories(PandaUIGlfwOpenGL PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
# The header of the loader is the one of this folder also where the target `glad` is somebody
# else's (the engine's, generated the same and private to its tree).
target_include_directories(PandaUIGlfwOpenGL SYSTEM PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Vendor/glad/include)

target_link_libraries(PandaUIGlfwOpenGL
    PUBLIC
        PandaUI
        glfw
    PRIVATE
        glad
)
