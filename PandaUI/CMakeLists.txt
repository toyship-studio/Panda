cmake_minimum_required(VERSION 3.22)
project(PandaUI)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# The folder builds on its own (this folder alone, as in the read-only mirror toyship-studio/PandaUI)
# and inside the engine alike. The library is complete the way Dear ImGui is: the backends and the
# example applications live in this folder. The backend on GLFW and OpenGL and the examples are
# built when the folder is the top-level project; the backend on Fern and Miren is the one the
# engine draws its UI with, so the engine root asks for it, and it is built elsewhere when asked
# for. Inside the engine the editor shows the gallery.
option(PANDAUI_BUILD_GALLERY "Build the PandaUI gallery library (examples/gallery)" ${PROJECT_IS_TOP_LEVEL})
option(PANDAUI_BUILD_BACKENDS "Build the PandaUI backend on GLFW and OpenGL (backends/glfw-opengl)" ${PROJECT_IS_TOP_LEVEL})
option(PANDAUI_BUILD_FERN_MIREN "Build the PandaUI backend on Fern and Miren (backends/fern-miren); Miren is fetched from its mirror when the target is absent" OFF)
option(PANDAUI_BUILD_EXAMPLES "Build the PandaUI example applications (examples/)" ${PROJECT_IS_TOP_LEVEL})
option(PANDAUI_BUILD_SMOKE "Build the PandaUI smoke tests (Smoke/)" ${PROJECT_IS_TOP_LEVEL})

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
)
# Yoga is linked and not seen. Whoever links PandaUI links Yoga with it, as with any library it
# stands on, and its headers are given to one source alone, the Flex layout: nothing else of the
# library can name a thing of Yoga (context/pandaui-layout.md, "The three layouts").
set_property(TARGET PandaUI APPEND PROPERTY INTERFACE_LINK_LIBRARIES "$<LINK_ONLY:yogacore>")
add_dependencies(PandaUI yogacore)
set_source_files_properties(src/PandaUI/Layout/FlexLayout.cpp PROPERTIES
    INCLUDE_DIRECTORIES "$<TARGET_PROPERTY:yogacore,INTERFACE_INCLUDE_DIRECTORIES>"
)

# The smoke tests: the layouts on a tree of views with no window behind it, and the solver of
# the layout by conditions built by itself.
if (PANDAUI_BUILD_SMOKE OR DESKTOP)
    add_subdirectory(Smoke)
endif ()

# The gallery (examples/gallery) is a library: the editor shows it in a tab (Help → UI Gallery) and
# the example application runs it on a backend. The engine root switches it on together with the
# editor; the folder built alone brings it with its examples.
if (PANDAUI_BUILD_GALLERY OR PANDAUI_BUILD_EXAMPLES)
    add_subdirectory(examples/gallery)
endif ()

# Backends: what draws a PandaUI draw list and feeds a context with the events of a window.
# glfw-opengl stands on nothing of the engine; fern-miren stands on its window and render
# libraries, which are useful on their own too.
if (PANDAUI_BUILD_BACKENDS OR PANDAUI_BUILD_EXAMPLES)
    add_subdirectory(backends/glfw-opengl)
endif ()
if (PANDAUI_BUILD_FERN_MIREN)
    add_subdirectory(backends/fern-miren)
endif ()

# Bindings for other languages (bindings/, and its README.md): the description of
# the API, the C ABI made from it (CPandaUI) and a module per language over that. Nothing of it
# is read, looked for or run unless asked for: -DPANDAUI_BINDINGS=c builds the C ABI alone,
# -DPANDAUI_BINDINGS=swift the Swift module with it, -DPANDAUI_BINDINGS=rust the Rust crate.
set(PANDAUI_BINDINGS "" CACHE STRING
    "The bindings of PandaUI to build: a list of `c` and of the languages of bindings/ (swift, rust); empty — none")
if (PANDAUI_BINDINGS)
    add_subdirectory(bindings)
endif ()

# The example applications: the gallery in a window of its own, and a screen written in Swift
# where the Swift module and the backend it is shown on are both built.
if (PANDAUI_BUILD_EXAMPLES)
    add_subdirectory(examples/gallery-glfw-opengl)
endif ()
if (TARGET PandaUISwift AND TARGET PandaUIGlfwOpenGL)
    add_subdirectory(examples/hello-swift)
endif ()
