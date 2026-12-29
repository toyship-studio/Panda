cmake_minimum_required(VERSION 3.22)
project(PandaAsync)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Built on its own (this folder alone, as in the read-only mirror toyship-studio/PandaAsync),
# PandaAsync brings its smoke test; inside the engine the desktop build adds it.
option(PANDAASYNC_BUILD_SMOKE "Build the PandaAsync smoke test" ${PROJECT_IS_TOP_LEVEL})

file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS src/*.cpp)
file(GLOB_RECURSE INCLUDE CONFIGURE_DEPENDS src/*.hpp include/PandaAsync/*.hpp)

# PandaAsync target

add_library(PandaAsync STATIC "${SOURCES}" "${INCLUDE}")

# PandaAsync is packaged into PandaSDK and statically linked into script modules
# (shared libraries), so it must be position-independent like the other SDK libs.
if (NOT MSVC)
    target_compile_options(PandaAsync PUBLIC -fPIC)
endif ()

target_include_directories(PandaAsync PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_include_directories(PandaAsync PUBLIC ${PROJECT_SOURCE_DIR}/include)

find_package(Threads REQUIRED)
target_link_libraries(PandaAsync PUBLIC Threads::Threads)
if (APPLE)
    target_link_libraries(PandaAsync PUBLIC objc) # AutoreleasePool
endif ()

# Smoke

if (PANDAASYNC_BUILD_SMOKE OR DESKTOP)
    add_subdirectory(Smoke)
endif ()
