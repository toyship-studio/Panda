cmake_minimum_required(VERSION 3.22)
project(Foundation)

# The folder builds on its own (this folder alone, as in the read-only mirror
# toyship-studio/Foundation) and inside the engine alike: it depends on nothing but the C++
# standard library and the threads of the system.
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS src/*.cpp)
file(GLOB_RECURSE INCLUDE CONFIGURE_DEPENDS src/*.hpp include/Foundation/*.hpp)

# Foundation target

add_library(Foundation STATIC "${SOURCES}" "${INCLUDE}")

target_include_directories(Foundation PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_include_directories(Foundation PUBLIC ${PROJECT_SOURCE_DIR}/include)

# The semaphore and the thread names are the system's.
find_package(Threads REQUIRED)
target_link_libraries(Foundation PUBLIC Threads::Threads)
