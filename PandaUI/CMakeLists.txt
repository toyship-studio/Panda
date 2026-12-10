cmake_minimum_required(VERSION 3.22)
project(PandaUI)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# The folder builds on its own (this folder alone, as in the read-only mirror toyship-studio/PandaUI)
# and inside the engine alike. The library is complete the way Dear ImGui is: the backends and the
# example applications live in this folder and are built when it is the top-level project; inside
# the engine the backend is the engine's own (Miren and Fern) and the editor shows the gallery.
option(PANDAUI_BUILD_GALLERY "Build the PandaUI gallery library (examples/gallery)" ${PROJECT_IS_TOP_LEVEL})
option(PANDAUI_BUILD_BACKENDS "Build the PandaUI backends (backends/)" ${PROJECT_IS_TOP_LEVEL})
option(PANDAUI_BUILD_EXAMPLES "Build the PandaUI example applications (examples/)" ${PROJECT_IS_TOP_LEVEL})

# What the library stands on. Inside the engine the targets are there already (the Vendor of the
# engine); alone, GLM and Yoga come from their own repositories at a pinned tag — the versions the
# engine vendors. stb_truetype is one header and lives in this folder.
include(FetchContent)
if (NOT TARGET glm)
    FetchContent_Declare(glm
        GIT_REPOSITORY https://github.com/g-truc/glm.git
        GIT_TAG 1.0.1
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(glm)
endif ()
if (NOT TARGET yogacore)
    # The library alone (the folder `yoga` of the repository): its tests and benchmarks stay out.
    FetchContent_Declare(yoga
        GIT_REPOSITORY https://github.com/facebook/yoga.git
        GIT_TAG v3.1.0
        GIT_SHALLOW TRUE
        SOURCE_SUBDIR yoga
    )
    FetchContent_MakeAvailable(yoga)
    # Yoga is part of the static graph of PandaUI, which is linked into shared libraries too.
    set_target_properties(yogacore PROPERTIES POSITION_INDEPENDENT_CODE ON)
endif ()
if (NOT TARGET stb_truetype)
    add_subdirectory(Vendor/stb_truetype)
endif ()

file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS src/PandaUI/*.cpp)
file(GLOB_RECURSE INCLUDE CONFIGURE_DEPENDS src/PandaUI/*.hpp include/PandaUI/*.hpp)

# PandaUI target

add_library(PandaUI STATIC "${SOURCES}" "${INCLUDE}")

# The SDK links PandaUI into shared script libraries as well as applications.
set_target_properties(PandaUI PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_include_directories(PandaUI PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_include_directories(PandaUI PUBLIC ${PROJECT_SOURCE_DIR}/include)

target_link_libraries(PandaUI
    PUBLIC
        glm
    PRIVATE
        stb_truetype
        yogacore
)

# The gallery (examples/gallery) is a library: the editor shows it in a tab (Help → UI Gallery) and
# the example application runs it on a backend. The engine root switches it on together with the
# editor; the folder built alone brings it with its examples.
if (PANDAUI_BUILD_GALLERY OR PANDAUI_BUILD_EXAMPLES)
    add_subdirectory(examples/gallery)
endif ()

# Backends: what draws a PandaUI draw list and feeds a context with the events of a window, for an
# application that does not stand on the engine.
if (PANDAUI_BUILD_BACKENDS OR PANDAUI_BUILD_EXAMPLES)
    add_subdirectory(backends/glfw-opengl)
endif ()

# The example applications: the gallery in a window of its own.
if (PANDAUI_BUILD_EXAMPLES)
    add_subdirectory(examples/gallery-glfw-opengl)
endif ()
