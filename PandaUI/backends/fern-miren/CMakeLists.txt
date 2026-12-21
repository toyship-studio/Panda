# PandaUI on the window and render libraries of the Panda engine, Fern and Miren
# (context/pandaui.md, "Backends"): the events of a window of Fern as PandaUI events, the cursor
# and the clipboard (Platform.hpp), and a renderer of PandaUI draw lists (Renderer.hpp) on the
# graphics API Miren draws with — Metal, Direct3D 11 or OpenGL. It is the backend of the engine,
# of its editor and of the games made with it, and of an application that draws with Miren
# without the engine. Renderer.hpp is usable alone by a program that feeds its contexts itself.
#
# shaders/ holds the two programs of the renderer, in HLSL. Miren takes shader text in the
# language of the graphics API of the build, so the shaders are cooked by whoever builds the
# application — with what cooks its other shaders — and given to Renderer::init. The engine bakes
# them with its own (cmake/shader_bake.cmake).

include(FetchContent)
set(PANDA_MIRROR_REF "main" CACHE STRING "Branch or tag of the toyship-studio mirrors a library fetches its neighbours at")
if (NOT TARGET Miren)
    # Miren brings Fern, and Fern brings Foundation and PandaAsync.
    FetchContent_Declare(Miren
        GIT_REPOSITORY https://github.com/toyship-studio/Miren.git
        GIT_TAG ${PANDA_MIRROR_REF}
    )
    FetchContent_MakeAvailable(Miren)
endif ()

add_library(PandaUIFernMiren STATIC
    src/Platform.cpp
    src/Renderer.cpp
    include/PandaUIFernMiren/Platform.hpp
    include/PandaUIFernMiren/Renderer.hpp
)
set_target_properties(PandaUIFernMiren PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_include_directories(PandaUIFernMiren PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

# Nothing else: what the backend may use is what PandaUI and Miren give it.
target_link_libraries(PandaUIFernMiren PUBLIC PandaUI Miren)

# The scopes of the built-in profiler (Foundation/Profile.hpp) are compiled in a Debug build, as
# in the engine.
if (CMAKE_BUILD_TYPE STREQUAL "Debug")
    target_compile_definitions(PandaUIFernMiren PRIVATE PROFILE)
endif ()
