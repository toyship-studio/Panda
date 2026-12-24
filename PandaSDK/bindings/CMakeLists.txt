# The game API for other languages (context/bindings.md): what PandaUI/bindings is for the
# interface, made here for Bamboo with the same steps (PandaUI/bindings/cmake/Bindings.cmake).
#
#   Bamboo.api.json   the description of the API: the rules of this folder (rules.json) and those
#                     of the SDK parts of the modules (Modules/<Module>/sdk/bindings.json);
#   CBamboo           the C ABI made from it, with the protocol of script classes written by hand
#                     (c/include/CBamboo/Scripts.h): how a class of another language is registered
#                     and its fields are written;
#   <language>/       what a language adds over the C ABI — its module of the game API. A language
#                     is a folder; adding one changes nothing of the others.
#
# Read only when the SDK is packaged for a language besides C++ (PANDA_SDK_LANGUAGES).

include("${PANDA_UI_DIRECTORY}/bindings/cmake/Bindings.cmake")

set(rules "${CMAKE_CURRENT_SOURCE_DIR}/rules.json")
foreach (_SDK_DIR ${PANDA_BUILTIN_MODULE_SDK_DIRS})
    if (EXISTS "${_SDK_DIR}/bindings.json")
        list(APPEND rules "${_SDK_DIR}/bindings.json")
    endif ()
endforeach ()

pandaui_bindings_describe(BambooApiDescription
    LIBRARY Bamboo
    OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/Bamboo.api.json"
    RULES ${rules}
    LIBRARY_DIRECTORIES "${PROJECT_SOURCE_DIR}/include" ${PANDA_SDK_MODULE_INCLUDE_DIRS}
    INCLUDE_DIRECTORIES "$<TARGET_PROPERTY:PandaSDK,INCLUDE_DIRECTORIES>"
    HEADERS ${INCLUDE}
    # The game API names types of the interface (a font, a picture of the UI): they are those
    # of PandaUI's own bindings, not described here again.
    IMPORTS CPandaUI
)

pandaui_bindings_c_library(CBamboo
    DESCRIPTION "${BambooApiDescription_FILE}"
    DESCRIBED_BY BambooApiDescription
    LIBRARY PandaSDK
    PROTOCOLS
    MODULE_HEADERS c/include/CBamboo/Scripts.h
    SOURCES c/src/Scripts.cpp
    IMPORTS CPandaUI
)
set_target_properties(CBamboo PROPERTIES EXCLUDE_FROM_ALL TRUE)

# panda_sdk_package(DESTINATION <folder of the package> FILES <file>... [DEPENDS <target>...])
#
# Files a language adds to the package of the SDK: the sources of its modules, the functions its
# projects are built with. Called by the folder of a language; PandaSDK/CMakeLists.txt copies
# what was named when it packages.
function(panda_sdk_package)
    cmake_parse_arguments(PARSE_ARGV 0 arg "" "DESTINATION" "FILES;DEPENDS")
    if (NOT arg_DESTINATION OR NOT arg_FILES)
        message(FATAL_ERROR "panda_sdk_package: DESTINATION and FILES are required")
    endif ()
    set_property(GLOBAL APPEND PROPERTY PANDA_SDK_LANGUAGE_PACKAGE_COMMANDS
        COMMAND ${CMAKE_COMMAND} -E make_directory "${PANDA_SDK_PACKAGE_DIR}/${arg_DESTINATION}"
        COMMAND ${CMAKE_COMMAND} -E copy ${arg_FILES} "${PANDA_SDK_PACKAGE_DIR}/${arg_DESTINATION}/"
    )
    set_property(GLOBAL APPEND PROPERTY PANDA_SDK_LANGUAGE_PACKAGE_DEPENDS ${arg_FILES} ${arg_DEPENDS})
endfunction()

foreach (language IN LISTS PANDA_SDK_LANGUAGE_IDS)
    if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${language}/CMakeLists.txt")
        add_subdirectory(${language})
    endif ()
endforeach ()
