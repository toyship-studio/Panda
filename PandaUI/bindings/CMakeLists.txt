# The bindings of PandaUI for other languages (README.md of this folder). PANDAUI_BINDINGS
# lists what is built:
#
#   c      the description of the API (api/) and the C ABI made from it (c/, the target CPandaUI);
#   swift  the Swift module over the C ABI (swift/) — and whatever else has a folder here.
#
# A language is a folder with its generator and its CMakeLists.txt; it stands on the description
# and on CPandaUI, so naming one brings `c` with it. Another language is added by adding its
# folder: nothing of the others, and nothing of this file, changes. With PANDAUI_BINDINGS empty
# this folder is not read at all (PandaUI/CMakeLists.txt).

set(PANDAUI_BINDINGS_LANGUAGES ${PANDAUI_BINDINGS})
list(REMOVE_DUPLICATES PANDAUI_BINDINGS_LANGUAGES)
list(REMOVE_ITEM PANDAUI_BINDINGS_LANGUAGES c)
foreach (language IN LISTS PANDAUI_BINDINGS_LANGUAGES)
    if (NOT language MATCHES "^[a-z0-9_-]+$" OR language STREQUAL "api"
            OR NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${language}/CMakeLists.txt")
        message(FATAL_ERROR
            "PANDAUI_BINDINGS: PandaUI has no bindings for '${language}' (PandaUI/bindings/${language}).")
    endif ()
endforeach ()

# The generators are Python scripts that need nothing but the standard library.
find_package(Python3 3.8 REQUIRED COMPONENTS Interpreter)

# ---- The description of the API: what every generator reads instead of the headers.
#
# Made from the public headers by Clang (api/extract.py) and made again when a header or the rules
# change. A ready description — the one a package of the library carries — is taken as it is with
# -DPANDAUI_API_DESCRIPTION=<file>: nothing reads the headers then, and no Clang is needed.
set(PANDAUI_API_DESCRIPTION "" CACHE FILEPATH
    "A ready description of the API of PandaUI (PandaUI.api.json); empty — it is made from the headers by Clang")

if (PANDAUI_API_DESCRIPTION)
    get_filename_component(PANDAUI_API_DESCRIPTION_FILE "${PANDAUI_API_DESCRIPTION}" ABSOLUTE BASE_DIR "${CMAKE_BINARY_DIR}")
    if (NOT EXISTS "${PANDAUI_API_DESCRIPTION_FILE}")
        message(FATAL_ERROR "PANDAUI_API_DESCRIPTION: there is no ${PANDAUI_API_DESCRIPTION_FILE}")
    endif ()
    add_custom_target(PandaUIApiDescription)
else ()
    # The compiler of the build may be any; the headers are read by a Clang of the machine, for
    # the machine: the description does not depend on the platform it was made on.
    find_program(PANDAUI_BINDINGS_CLANG
        NAMES clang++ clang++-21 clang++-20 clang++-19 clang++-18 clang++-17 clang++-16 clang++-15
        DOC "The Clang that reads the headers of PandaUI for the description of its API")
    if (NOT PANDAUI_BINDINGS_CLANG)
        message(FATAL_ERROR
            "PANDAUI_BINDINGS: the description of the API of PandaUI is read from its headers by Clang, and no "
            "clang++ was found. Install Clang, name one with -DPANDAUI_BINDINGS_CLANG=<clang++>, or build from a "
            "ready description with -DPANDAUI_API_DESCRIPTION=<PandaUI.api.json>.")
    endif ()
    set(PANDAUI_API_DESCRIPTION_FILE "${CMAKE_CURRENT_BINARY_DIR}/PandaUI.api.json")
    file(GLOB_RECURSE PANDAUI_BINDINGS_HEADERS CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/include/PandaUI/*.hpp")
    set(include_directories "$<TARGET_PROPERTY:PandaUI,INCLUDE_DIRECTORIES>")
    add_custom_command(
        OUTPUT "${PANDAUI_API_DESCRIPTION_FILE}"
        COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/api/extract.py"
            --rules "${CMAKE_CURRENT_SOURCE_DIR}/api/rules.json"
            --output "${PANDAUI_API_DESCRIPTION_FILE}"
            --clang "${PANDAUI_BINDINGS_CLANG}"
            --std "c++${CMAKE_CXX_STANDARD}"
            "$<$<BOOL:${include_directories}>:-I$<JOIN:${include_directories},;-I>>"
        DEPENDS
            "${CMAKE_CURRENT_SOURCE_DIR}/api/extract.py"
            "${CMAKE_CURRENT_SOURCE_DIR}/api/rules.json"
            ${PANDAUI_BINDINGS_HEADERS}
        COMMAND_EXPAND_LISTS
        VERBATIM
        COMMENT "Describing the API of PandaUI (PandaUI.api.json)"
    )
    add_custom_target(PandaUIApiDescription DEPENDS "${PANDAUI_API_DESCRIPTION_FILE}")
endif ()

add_subdirectory(c)
foreach (language IN LISTS PANDAUI_BINDINGS_LANGUAGES)
    add_subdirectory(${language})
endforeach ()
