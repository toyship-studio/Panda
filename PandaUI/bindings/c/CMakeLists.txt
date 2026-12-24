# CPandaUI: the C ABI of PandaUI. The header and the adapter are written by generate.py from the
# description of the API; the adapter is C++ over the library, so the target links PandaUI — the
# copy the windows of the program draw with.

# A language that loads the library at run time (Python, C#) needs it shared; one that links it
# (Swift, Rust) takes the static library, as the program has one copy of PandaUI then.
option(PANDAUI_BINDINGS_SHARED "Build CPandaUI as a shared library, PandaUI inside it" OFF)
set(shared "")
if (PANDAUI_BINDINGS_SHARED)
    set(shared SHARED)
endif ()

pandaui_bindings_c_library(CPandaUI ${shared}
    DESCRIPTION "${PANDAUI_API_DESCRIPTION_FILE}"
    DESCRIBED_BY PandaUIApiDescription
    LIBRARY PandaUI
    # For the host of an interface written in another language: the view of a reference.
    SOURCES src/Host.cpp include/CPandaUI/Host.hpp
)
target_include_directories(CPandaUI PUBLIC "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>")
set_target_properties(CPandaUI PROPERTIES
    CPANDAUI_HOST_HEADER "${CMAKE_CURRENT_SOURCE_DIR}/include/CPandaUI/Host.hpp"
)
