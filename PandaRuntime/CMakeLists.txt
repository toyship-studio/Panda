project(PandaRuntime)

set(CMAKE_CXX_STANDARD 20)

# The smallest runtime of an exported game (context/export.md). It reaches a game in the library
# PandaRuntime of the package of the SDK, together with the engine (PandaSDK/CMakeLists.txt).
set(entry_point Desktop)
if (PLATFORM_IOS)
    set(entry_point IOS)
endif ()
file(GLOB_RECURSE RUNTIME_SOURCES CONFIGURE_DEPENDS src/*.cpp src/*.mm)
file(GLOB_RECURSE RUNTIME_INCLUDE CONFIGURE_DEPENDS include/*.h src/*.hpp)
list(FILTER RUNTIME_SOURCES EXCLUDE REGEX "/src/EntryPoint/")
file(GLOB RUNTIME_ENTRY_POINT CONFIGURE_DEPENDS src/EntryPoint/${entry_point}/*)

add_library(PandaRuntime STATIC ${RUNTIME_SOURCES} ${RUNTIME_ENTRY_POINT} ${RUNTIME_INCLUDE})
target_include_directories(PandaRuntime PUBLIC include PRIVATE src ${PANDA_DIRECTORY}/src)
target_link_libraries(PandaRuntime PUBLIC Panda PandaModules)
set_target_properties(PandaRuntime PROPERTIES EXCLUDE_FROM_ALL TRUE)
