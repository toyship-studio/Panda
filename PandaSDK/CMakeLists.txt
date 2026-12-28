project(PandaSDK)

if (CMAKE_BUILD_TYPE STREQUAL "Debug")
    add_compile_options(-DPROFILE)
endif ()

set(CMAKE_CXX_STANDARD 20)

# ---- The script API: Bamboo ----
file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS src/*.cpp)
file(GLOB_RECURSE INCLUDE CONFIGURE_DEPENDS src/*.hpp include/*.hpp)

# The SDK parts of the modules (context/plugins.md) are a part of it: sdk/include/Bamboo is the
# scripting API of the module, sdk/src its implementation against the table of the host, found by
# its name and version. The headers ship in the package as include/Bamboo/….
get_property(PANDA_MODULE_SDK_DIRS GLOBAL PROPERTY PANDA_MODULE_SDK_DIRS)
get_property(PANDA_MODULE_INCLUDE_DIRS GLOBAL PROPERTY PANDA_MODULE_INCLUDE_DIRS)
set(PANDA_SDK_MODULE_INCLUDE_DIRS "")
set(PANDA_SDK_MODULE_PRIVATE_INCLUDE_DIRS "")
foreach (_SDK_DIR IN LISTS PANDA_MODULE_SDK_DIRS)
    file(GLOB_RECURSE _SDK_SOURCES CONFIGURE_DEPENDS ${_SDK_DIR}/src/*.cpp)
    file(GLOB_RECURSE _SDK_HEADERS CONFIGURE_DEPENDS ${_SDK_DIR}/include/*.hpp)
    list(APPEND SOURCES ${_SDK_SOURCES})
    list(APPEND INCLUDE ${_SDK_HEADERS})
    list(APPEND PANDA_SDK_MODULE_INCLUDE_DIRS ${_SDK_DIR}/include)
    list(APPEND PANDA_SDK_MODULE_PRIVATE_INCLUDE_DIRS ${_SDK_DIR}/src) # the headers of the part itself
endforeach ()

add_library(PandaSDK STATIC ${SOURCES} ${INCLUDE})
if (NOT MSVC)
    target_compile_options(PandaSDK PUBLIC -fPIC)
endif ()
target_include_directories(PandaSDK
    PUBLIC include ${PANDA_DIRECTORY}/include ${PANDA_UI_DIRECTORY}/include ${PANDA_SDK_MODULE_INCLUDE_DIRS}
        ${PANDA_MODULE_INCLUDE_DIRS} # the ABI of the tables of the modules
    PRIVATE src ${PANDA_SDK_MODULE_PRIVATE_INCLUDE_DIRS}
)
target_link_libraries(PandaSDK PUBLIC PandaUI PandaAsync Fern) # Fern: the network layer of Bamboo::Net
set_target_properties(PandaSDK PROPERTIES EXCLUDE_FROM_ALL TRUE)

# ---- The package ----
# The SDK a project is built with: bin/PandaSDK, made by the target PandaSDKPackage
# (scripts/build_panda_sdk*). Every tree of the engine writes the parts the platforms share —
# headers, documents, languages, resources — and its own lib/<platform>.
set(PANDA_SDK_PACKAGE_DIR ${BIN_DIRECTORY}/PandaSDK)
if (PLATFORM_IOS AND CMAKE_OSX_SYSROOT MATCHES "[Ss]imulator")
    set(PANDA_SDK_PLATFORM ios-simulator)
elseif (PLATFORM_IOS)
    set(PANDA_SDK_PLATFORM ios-device)
elseif (PLATFORM_MACOS)
    set(PANDA_SDK_PLATFORM macos)
elseif (PLATFORM_WIN32)
    set(PANDA_SDK_PLATFORM windows)
elseif (PLATFORM_LINUX)
    set(PANDA_SDK_PLATFORM linux)
else ()
    message(FATAL_ERROR "The SDK is packaged for no such platform")
endif ()

# panda_sdk_package(DESTINATION <folder of the package>
#                   [FOLDERS <folder>...] [FILES <file>...] [DEPENDS <target>...])
#
# A part of the package: what is in the folders, and the files. A change of any of them packages
# anew.
function(panda_sdk_package)
    cmake_parse_arguments(PARSE_ARGV 0 arg "" "DESTINATION" "FOLDERS;FILES;DEPENDS")
    set(destination "${PANDA_SDK_PACKAGE_DIR}/${arg_DESTINATION}")
    set(commands COMMAND ${CMAKE_COMMAND} -E make_directory "${destination}")
    set(files "")
    foreach (folder IN LISTS arg_FOLDERS)
        get_filename_component(folder "${folder}" ABSOLUTE)
        list(APPEND commands COMMAND ${CMAKE_COMMAND} -E copy_directory "${folder}" "${destination}")
        file(GLOB_RECURSE found CONFIGURE_DEPENDS "${folder}/*")
        list(FILTER found EXCLUDE REGEX "\\.DS_Store$")
        list(APPEND files ${found})
    endforeach ()
    foreach (file IN LISTS arg_FILES)
        get_filename_component(file "${file}" ABSOLUTE)
        list(APPEND commands COMMAND ${CMAKE_COMMAND} -E copy "${file}" "${destination}/")
        list(APPEND files "${file}")
    endforeach ()
    set_property(GLOBAL APPEND PROPERTY PANDA_SDK_PACKAGE_COMMANDS ${commands})
    set_property(GLOBAL APPEND PROPERTY PANDA_SDK_PACKAGE_DEPENDS ${files} ${arg_DEPENDS})
endfunction()

# The headers of the script API and of what its headers include, and the one of the runtime. The
# third-party ones lie apart: a build takes them as system headers, without the warnings of code
# that is not ours.
set(_BAMBOO_HEADERS include/Bamboo)
foreach (_DIR IN LISTS PANDA_SDK_MODULE_INCLUDE_DIRS)
    list(APPEND _BAMBOO_HEADERS ${_DIR}/Bamboo)
endforeach ()
panda_sdk_package(DESTINATION include/Bamboo FOLDERS ${_BAMBOO_HEADERS})
panda_sdk_package(DESTINATION include/PandaUI FOLDERS ${PANDA_UI_DIRECTORY}/include/PandaUI)
panda_sdk_package(DESTINATION include/PandaAsync FOLDERS ${PANDA_ASYNC_DIRECTORY}/include/PandaAsync)
panda_sdk_package(DESTINATION include/Fern FOLDERS ${FERN_DIRECTORY}/include/Fern)
panda_sdk_package(DESTINATION include/Foundation FOLDERS ${FOUNDATION_DIRECTORY}/include/Foundation)
panda_sdk_package(DESTINATION include/Panda/ScriptEngine/ABI FOLDERS ${PANDA_DIRECTORY}/include/Panda/ScriptEngine/ABI)
panda_sdk_package(DESTINATION include/PandaRuntime FOLDERS ${PANDA_ROOT_DIRECTORY}/PandaRuntime/include/PandaRuntime)
panda_sdk_package(DESTINATION vendor/include/glm FOLDERS ${VENDOR_DIRECTORY}/glm/glm)

# What the editor puts into the data of a game (GameExporter): the resources of the engine and of
# every module — those a game does not use are left out there —, and the notices.
get_property(PANDA_MODULE_DATA_RESOURCE_FOLDERS GLOBAL PROPERTY PANDA_MODULE_DATA_RESOURCE_FOLDERS)
get_property(PANDA_MODULE_SHADER_RESOURCE_FOLDERS GLOBAL PROPERTY PANDA_MODULE_SHADER_RESOURCE_FOLDERS)
file(GLOB _ENGINE_RESOURCES LIST_DIRECTORIES true ${PANDA_DIRECTORY}/resources/default-*)
list(FILTER _ENGINE_RESOURCES EXCLUDE REGEX "/default-shaders$") # their sources: the generated ones are below
foreach (_FOLDER IN LISTS _ENGINE_RESOURCES PANDA_MODULE_DATA_RESOURCE_FOLDERS)
    get_filename_component(_NAME ${_FOLDER} NAME)
    panda_sdk_package(DESTINATION resources/common/${_NAME} FOLDERS ${_FOLDER})
endforeach ()
foreach (_FOLDER IN LISTS PANDA_ENGINE_GENERATED_RESOURCE_FOLDERS PANDA_MODULE_SHADER_RESOURCE_FOLDERS)
    get_filename_component(_NAME ${_FOLDER} NAME)
    panda_sdk_package(DESTINATION resources/shaders/${PANDA_SHADER_RESOURCE_BACKEND}/${_NAME} FOLDERS ${_FOLDER})
endforeach ()
panda_sdk_package(DESTINATION . FILES ${PANDA_ROOT_DIRECTORY}/LICENSE.txt ${PANDA_ROOT_DIRECTORY}/THIRD_PARTY_NOTICES.txt)

panda_sdk_package(DESTINATION docs FOLDERS docs)
panda_sdk_package(DESTINATION cmake FOLDERS cmake)

# What a new project begins with in every language: the assets, the rules for an agent.
panda_sdk_package(DESTINATION template FOLDERS template)

# The languages a project is written in (context/bindings.md), one for the whole project. A
# language is a folder of languages/: what the editor reads of it (language.json), what a new
# project has of the language (template/), and how its scripts are built where cmake builds them
# (language.cmake). C++ is always there and needs nothing else. Another language is there when the
# tree was configured for it (PANDA_SDK_LANGUAGES), with what it stands on: the C ABI of PandaUI and
# of the game API, and the modules of the language over it (bindings/).
foreach (_LANGUAGE cpp ${PANDA_SDK_LANGUAGE_IDS})
    panda_sdk_package(DESTINATION languages/${_LANGUAGE} FOLDERS languages/${_LANGUAGE})
endforeach ()
set(PANDA_SDK_C_LIBRARIES "")
if (PANDA_SDK_LANGUAGE_IDS)
    add_subdirectory(bindings)
    set(PANDA_SDK_C_LIBRARIES CPandaUI CBamboo)
    foreach (_C_LIBRARY IN LISTS PANDA_SDK_C_LIBRARIES)
        get_target_property(_C_LIBRARY_DESCRIPTION ${_C_LIBRARY} BINDINGS_DESCRIPTION_FILE)
        get_target_property(_C_LIBRARY_FILES ${_C_LIBRARY} BINDINGS_MODULE_FILES)
        panda_sdk_package(DESTINATION bindings FILES ${_C_LIBRARY_DESCRIPTION} DEPENDS ${_C_LIBRARY})
        panda_sdk_package(DESTINATION include/${_C_LIBRARY} FILES ${_C_LIBRARY_FILES} DEPENDS ${_C_LIBRARY})
    endforeach ()
endif ()

# What a project is linked with, by cmake and by the package manager of Swift: two libraries of
# lib/<platform> with nothing in both. PandaSDK is what the scripts need: the script API with its C
# form, the interface and what they stand on. PandaRuntime is what a game has besides: the runtime,
# the engine with every module and the third-party code. One library of all of it would bring parts of
# the engine into the scripts: a linker takes the first object that has what it looks for, and that
# may be a copy of a template of the standard library.
#
# Not a tree of Xcode: two sources of a target with one name, such as the FontAPI.cpp of Assets and of
# UI, have objects there whose names cmake does not know.
if (CMAKE_GENERATOR STREQUAL "Xcode")
    message(STATUS "The PandaSDK is not packaged by a tree of Xcode")
    return()
endif ()

# panda_sdk_library(<name> <target or objects>...): the library <name> of the objects.
function(panda_sdk_library name)
    list(TRANSFORM ARGN REPLACE "^([^$]+)$" "$<TARGET_OBJECTS:\\1>")
    set(folder "${CMAKE_CURRENT_BINARY_DIR}/package")
    file(CONFIGURE OUTPUT "${folder}/${name}.c" CONTENT "const char ${name}Library = 0;\n") # a source of its own
    add_library(${name}Archive STATIC "${folder}/${name}.c" ${ARGN})
    set_target_properties(${name}Archive PROPERTIES
        OUTPUT_NAME ${name}
        ARCHIVE_OUTPUT_DIRECTORY "${folder}"
        LINKER_LANGUAGE CXX
        EXCLUDE_FROM_ALL TRUE
    )
endfunction()

panda_sdk_library(PandaSDK
    PandaSDK ${PANDA_SDK_C_LIBRARIES} PandaUI yogacore PandaAsync Foundation
    "$<FILTER:$<TARGET_OBJECTS:Fern>,INCLUDE,/src/Net/>" # the network of Bamboo::Net, and no window
)
get_property(PANDA_MODULE_TARGETS GLOBAL PROPERTY PANDA_MODULE_TARGETS)
set(_GAME_PARTS
    PandaRuntime PandaModules ${PANDA_MODULE_TARGETS} Panda PandaUIFernMiren Miren Rain
    box2d box3d cgltf miniaudio stb_image bc7decomp yaml-cpp
)
if (DESKTOP)
    list(APPEND _GAME_PARTS glad) # the loader of OpenGL: a phone has OpenGL ES in its SDK
endif ()
if (PLATFORM_LINUX)
    list(APPEND _GAME_PARTS glfw)
endif ()
panda_sdk_library(PandaRuntime ${_GAME_PARTS} "$<FILTER:$<TARGET_OBJECTS:Fern>,EXCLUDE,/src/Net/>")

# What a build with them has to know of them: the graphics API they are built for — the shaders of
# a game are those of it — and the oldest macOS or iOS they run on, which a game takes over.
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/platform.json" CONTENT
"{
    \"shaders\": \"${PANDA_SHADER_RESOURCE_BACKEND}\",
    \"deploymentTarget\": \"${CMAKE_OSX_DEPLOYMENT_TARGET}\"
}
" @ONLY)
panda_sdk_package(DESTINATION lib/${PANDA_SDK_PLATFORM} FILES "${CMAKE_CURRENT_BINARY_DIR}/platform.json")

panda_bundled_cmake_copy_commands(PANDA_SDK_BUNDLED_CMAKE_COPY_COMMANDS "${PANDA_SDK_PACKAGE_DIR}/tools")
panda_bundled_slang_copy_commands(PANDA_SDK_BUNDLED_SLANG_COPY_COMMANDS "${PANDA_SDK_PACKAGE_DIR}/tools")

# The stamp lies in the package: a package that was wiped is made again by the next build. What an
# earlier one had goes first: a header or a library of another build is not left to be used.
get_property(_COMMANDS GLOBAL PROPERTY PANDA_SDK_PACKAGE_COMMANDS)
get_property(_DEPENDS GLOBAL PROPERTY PANDA_SDK_PACKAGE_DEPENDS)
set(PANDA_SDK_PLATFORM_LIB_DIR "${PANDA_SDK_PACKAGE_DIR}/lib/${PANDA_SDK_PLATFORM}")
set(PANDA_SDK_PACKAGE_STAMP "${PANDA_SDK_PLATFORM_LIB_DIR}/.package.stamp")
set(_FORMER include vendor docs bindings languages template cmake lib/${PANDA_SDK_PLATFORM} resources/common
    resources/shaders/${PANDA_SHADER_RESOURCE_BACKEND})
list(TRANSFORM _FORMER PREPEND "${PANDA_SDK_PACKAGE_DIR}/")
add_custom_command(OUTPUT "${PANDA_SDK_PACKAGE_STAMP}"
    COMMAND ${CMAKE_COMMAND} "-DLANGUAGES=${CMAKE_CURRENT_SOURCE_DIR}/languages"
        -P "${PANDA_ROOT_DIRECTORY}/cmake/check_project_templates.cmake"
    COMMAND ${CMAKE_COMMAND} -E rm -rf ${_FORMER}
    ${_COMMANDS}
    COMMAND ${CMAKE_COMMAND} -E copy "$<TARGET_FILE:PandaSDKArchive>" "$<TARGET_FILE:PandaRuntimeArchive>"
        "${PANDA_SDK_PLATFORM_LIB_DIR}/"
    ${PANDA_SDK_BUNDLED_CMAKE_COPY_COMMANDS}
    ${PANDA_SDK_BUNDLED_SLANG_COPY_COMMANDS}
    COMMAND ${CMAKE_COMMAND} -E touch "${PANDA_SDK_PACKAGE_STAMP}"
    DEPENDS PandaSDKArchive PandaRuntimeArchive ${PANDA_SHADER_BAKE_TARGET}
        "${PANDA_ROOT_DIRECTORY}/cmake/check_project_templates.cmake" ${_DEPENDS}
    COMMENT "Packaging the PandaSDK"
    VERBATIM
)
add_custom_target(PandaSDKPackage DEPENDS "${PANDA_SDK_PACKAGE_STAMP}")
set_target_properties(PandaSDKPackage PROPERTIES EXCLUDE_FROM_ALL TRUE)

# ---- Smoke test of the public Bamboo::Async ----
if (DESKTOP)
    add_executable(BambooAsyncSmoke test/AsyncSmokeTest.cpp)
    target_link_libraries(BambooAsyncSmoke PRIVATE PandaSDK)
    set_target_properties(BambooAsyncSmoke PROPERTIES EXCLUDE_FROM_ALL TRUE)
endif ()
