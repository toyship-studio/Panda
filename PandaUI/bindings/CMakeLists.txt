# The bindings of PandaUI for other languages (README.md of this folder). PANDAUI_BINDINGS
# lists what is built:
#
#   c      the description of the API (api/) and the C ABI made from it (c/, the target CPandaUI);
#   swift  the Swift module over the C ABI (swift/) — and whatever else has a folder here.
#
# A language is a folder with its generator and its CMakeLists.txt; it stands on the description
# and on CPandaUI, so naming one brings `c` with it. Another language is added by adding its
# folder: nothing of the others, and nothing of this file, changes. With PANDAUI_BINDINGS empty
# this folder is not read at all (PandaUI/CMakeLists.txt). The steps themselves are the functions
# of cmake/Bindings.cmake: a library that stands on PandaUI makes its own bindings with them.

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/Bindings.cmake")

set(PANDAUI_BINDINGS_LANGUAGES ${PANDAUI_BINDINGS})
list(REMOVE_DUPLICATES PANDAUI_BINDINGS_LANGUAGES)
list(REMOVE_ITEM PANDAUI_BINDINGS_LANGUAGES c)
foreach (language IN LISTS PANDAUI_BINDINGS_LANGUAGES)
    if (NOT language MATCHES "^[a-z0-9_-]+$" OR language MATCHES "^(api|cmake)$"
            OR NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${language}/CMakeLists.txt")
        message(FATAL_ERROR
            "PANDAUI_BINDINGS: PandaUI has no bindings for '${language}' (PandaUI/bindings/${language}).")
    endif ()
endforeach ()

# ---- The description of the API: what every generator reads instead of the headers.
#
# Made from the public headers by Clang (api/extract.py) and made again when a header or the rules
# change. A ready description — the one a package of the library carries — is taken as it is with
# -DPANDAUI_API_DESCRIPTION=<file>: nothing reads the headers then, and no Clang is needed.
set(PANDAUI_API_DESCRIPTION "" CACHE FILEPATH
    "A ready description of the API of PandaUI (PandaUI.api.json); empty — it is made from the headers by Clang")

file(GLOB_RECURSE PANDAUI_BINDINGS_HEADERS CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/include/PandaUI/*.hpp")
set(ready "")
if (PANDAUI_API_DESCRIPTION)
    set(ready READY "${PANDAUI_API_DESCRIPTION}")
endif ()
pandaui_bindings_describe(PandaUIApiDescription
    LIBRARY PandaUI
    OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/PandaUI.api.json"
    RULES "${CMAKE_CURRENT_SOURCE_DIR}/api/rules.json"
    LIBRARY_DIRECTORIES "${PROJECT_SOURCE_DIR}/include"
    INCLUDE_DIRECTORIES "$<TARGET_PROPERTY:PandaUI,INCLUDE_DIRECTORIES>"
    HEADERS ${PANDAUI_BINDINGS_HEADERS}
    ${ready}
)
set(PANDAUI_API_DESCRIPTION_FILE "${PandaUIApiDescription_FILE}")

add_subdirectory(c)
foreach (language IN LISTS PANDAUI_BINDINGS_LANGUAGES)
    add_subdirectory(${language})
endforeach ()
