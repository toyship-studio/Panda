cmake_minimum_required(VERSION 3.22)
project(Foundation)

# Foundation is the base Fern stands on, and a part of its folder: it has no repository of its
# own, whoever takes Fern takes it along (Fern/CMakeLists.txt adds this folder). It depends on
# nothing but the C++ standard library and the threads of the system.
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS src/*.cpp)
file(GLOB_RECURSE INCLUDE CONFIGURE_DEPENDS src/*.hpp include/Foundation/*.hpp)

# Foundation target

add_library(Foundation STATIC "${SOURCES}" "${INCLUDE}")
# Foundation is packaged into the PandaSDK and linked into the script library of a game — a
# shared library — so its objects are position-independent, like those of the other libraries
# that go there (PandaSDK, PandaAsync, PandaUI).
set_target_properties(Foundation PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_include_directories(Foundation PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_include_directories(Foundation PUBLIC ${PROJECT_SOURCE_DIR}/include)

# The semaphore and the thread names are the system's.
find_package(Threads REQUIRED)
target_link_libraries(Foundation PUBLIC Threads::Threads)
