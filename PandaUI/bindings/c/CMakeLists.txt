# CPandaUI: the C ABI of PandaUI. The header and the adapter are written by generate.py from the
# description of the API; the adapter is C++ over the library, so the target links PandaUI — the
# copy the windows of the program draw with.

set(CPANDAUI_GENERATED_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated")
set(CPANDAUI_INCLUDE_DIRECTORY "${CPANDAUI_GENERATED_DIRECTORY}/include")
set(CPANDAUI_HEADER "${CPANDAUI_INCLUDE_DIRECTORY}/CPandaUI/CPandaUI.h")
set(CPANDAUI_MODULEMAP "${CPANDAUI_INCLUDE_DIRECTORY}/CPandaUI/module.modulemap")
set(CPANDAUI_SOURCE "${CPANDAUI_GENERATED_DIRECTORY}/CPandaUI.cpp")

add_custom_command(
    OUTPUT "${CPANDAUI_HEADER}" "${CPANDAUI_MODULEMAP}" "${CPANDAUI_SOURCE}"
    COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/generate.py"
        --description "${PANDAUI_API_DESCRIPTION_FILE}"
        --header "${CPANDAUI_HEADER}"
        --modulemap "${CPANDAUI_MODULEMAP}"
        --source "${CPANDAUI_SOURCE}"
    DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/generate.py"
        "${PANDAUI_API_DESCRIPTION_FILE}"
        PandaUIApiDescription
    VERBATIM
    COMMENT "Writing the C ABI of PandaUI (CPandaUI.h, CPandaUI.cpp)"
)

# A language that loads the library at run time (Python, C#) needs it shared; one that links it
# (Swift, Rust) takes the static library, as the program has one copy of PandaUI then.
option(PANDAUI_BINDINGS_SHARED "Build CPandaUI as a shared library, PandaUI inside it" OFF)
if (PANDAUI_BINDINGS_SHARED)
    set(CPANDAUI_LIBRARY_TYPE SHARED)
else ()
    set(CPANDAUI_LIBRARY_TYPE STATIC)
endif ()

add_library(CPandaUI ${CPANDAUI_LIBRARY_TYPE}
    "${CPANDAUI_SOURCE}"
    "${CPANDAUI_HEADER}"
    src/Runtime.cpp
    src/Runtime.hpp
    include/CPandaUI/Host.hpp
)
set_target_properties(CPandaUI PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(CPandaUI
    PUBLIC
        "$<BUILD_INTERFACE:${CPANDAUI_INCLUDE_DIRECTORY}>"
        "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>"
    PRIVATE
        src
)
target_link_libraries(CPandaUI PUBLIC PandaUI)
if (PANDAUI_BINDINGS_SHARED)
    target_compile_definitions(CPandaUI PUBLIC CPANDAUI_SHARED PRIVATE CPANDAUI_BUILD)
endif ()

# What the generators of the languages and a package of the library take from here.
set_target_properties(CPandaUI PROPERTIES
    PANDAUI_API_DESCRIPTION_FILE "${PANDAUI_API_DESCRIPTION_FILE}"
    CPANDAUI_HEADER "${CPANDAUI_HEADER}"
    CPANDAUI_MODULEMAP "${CPANDAUI_MODULEMAP}"
    CPANDAUI_HOST_HEADER "${CMAKE_CURRENT_SOURCE_DIR}/include/CPandaUI/Host.hpp"
    CPANDAUI_MODULE_DIRECTORY "${CPANDAUI_INCLUDE_DIRECTORY}/CPandaUI"
)
