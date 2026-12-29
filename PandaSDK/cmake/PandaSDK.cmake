# The PandaSDK for cmake. A project includes this file by the link to the SDK the editor makes in
# it, .Panda/sdk: its files name no path of a machine.
#
#   PandaSDK::PandaSDK       the script API: what the scripts of a project are linked with
#   PandaSDK::PandaRuntime   the runtime with the engine: what a game is linked with besides
#   panda_add_scripts()      Scripts/<Name>/CMakeLists.txt of a project (PandaScripts.cmake)
#   panda_add_game()         Export/CMakeLists.txt of a project (PandaGame.cmake)

# An export includes the SDK twice: for the game, and in the CMakeLists.txt of the scripts.
if (TARGET PandaSDK::PandaSDK)
    return()
endif ()

get_filename_component(PandaSDK_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
if (IOS)
    set(_PANDA_SDK_PLATFORM ios)
elseif (APPLE)
    set(_PANDA_SDK_PLATFORM macos)
elseif (WIN32)
    set(_PANDA_SDK_PLATFORM windows)
else ()
    set(_PANDA_SDK_PLATFORM linux)
endif ()
set(_PANDA_SDK_LIB_DIR "${PandaSDK_ROOT}/lib/${_PANDA_SDK_PLATFORM}")
if (NOT EXISTS "${_PANDA_SDK_LIB_DIR}/platform.json")
    message(FATAL_ERROR "The PandaSDK at ${PandaSDK_ROOT} is not packaged for this platform: ${_PANDA_SDK_LIB_DIR} is not there.")
endif ()

# A game runs on nothing older than its libraries do: what is built with this SDK is built for the
# system the libraries are built for, unless it asks for a newer one (-DCMAKE_OSX_DEPLOYMENT_TARGET, or
# a set() of it before this file). Everything of the build reads this one value: the compilers,
# Xcode, and the tools of the languages (cargo, zig).
if (APPLE)
    file(READ "${_PANDA_SDK_LIB_DIR}/platform.json" _PANDA_SDK_FACTS)
    string(JSON _PANDA_SDK_OLDEST GET "${_PANDA_SDK_FACTS}" deploymentTarget)
    if (NOT CMAKE_OSX_DEPLOYMENT_TARGET OR CMAKE_OSX_DEPLOYMENT_TARGET VERSION_LESS _PANDA_SDK_OLDEST)
        set(CMAKE_OSX_DEPLOYMENT_TARGET "${_PANDA_SDK_OLDEST}")
    endif ()
endif ()

# The scripts are a library the editor loads, and a library a project adds to them is linked into it:
# its code is position-independent, which only some systems make by themselves. So a library added on
# one of them builds on the others, unless the project says otherwise before this file.
if (NOT DEFINED CMAKE_POSITION_INDEPENDENT_CODE)
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
endif ()

# One project of Xcode is built for a device and for the simulator, whichever is chosen in Xcode, and
# only the build knows for which: Xcode puts the end of its name here, "-simulator" or nothing.
if (IOS)
    string(APPEND _PANDA_SDK_LIB_DIR "$(LLVM_TARGET_TRIPLE_SUFFIX)")
endif ()

# What the script API calls of the system: the network (Bamboo::Net).
if (WIN32)
    set(_PANDA_SDK_SYSTEM winhttp ws2_32)
elseif (APPLE)
    set(_PANDA_SDK_SYSTEM "-framework Foundation")
else ()
    set(_PANDA_SDK_SYSTEM curl pthread)
endif ()
add_library(PandaSDK::PandaSDK STATIC IMPORTED)
set_target_properties(PandaSDK::PandaSDK PROPERTIES
    IMPORTED_LOCATION "${_PANDA_SDK_LIB_DIR}/${CMAKE_STATIC_LIBRARY_PREFIX}PandaSDK${CMAKE_STATIC_LIBRARY_SUFFIX}"
    INTERFACE_LINK_LIBRARIES "${_PANDA_SDK_SYSTEM}"
    # The headers of the engine are ordinary include directories (SYSTEM — cmake 3.25), so a build
    # follows them; the third-party ones are system ones: their warnings are not the project's.
    INTERFACE_INCLUDE_DIRECTORIES "${PandaSDK_ROOT}/include;${PandaSDK_ROOT}/vendor/include"
    INTERFACE_SYSTEM_INCLUDE_DIRECTORIES "${PandaSDK_ROOT}/vendor/include"
    SYSTEM FALSE
)
# The headers of the engine and the sources of a project are UTF-8. MSVC would read them in the
# code page of the machine and write the text of a literal in it.
if (MSVC)
    set_property(TARGET PandaSDK::PandaSDK PROPERTY INTERFACE_COMPILE_OPTIONS "$<$<COMPILE_LANGUAGE:C,CXX>:/utf-8>")
endif ()

# What a game calls of the system.
if (WIN32)
    set(_PANDA_SDK_SYSTEM opengl32 gdi32 user32 shell32 d3d11 dxgi d3dcompiler dxguid)
elseif (IOS)
    set(_PANDA_SDK_SYSTEM UIKit OpenGLES Metal MetalKit QuartzCore CFNetwork SystemConfiguration CoreFoundation CoreAudio
        AudioToolbox AVFoundation)
    list(TRANSFORM _PANDA_SDK_SYSTEM PREPEND "-framework ")
elseif (APPLE)
    set(_PANDA_SDK_SYSTEM Cocoa IOKit CoreFoundation CoreServices OpenGL Metal QuartzCore CoreAudio AudioToolbox)
    list(TRANSFORM _PANDA_SDK_SYSTEM PREPEND "-framework ")
else ()
    set(_PANDA_SDK_SYSTEM GL X11 Xi Xcursor Xinerama Xrandr dl m)
endif ()
add_library(PandaSDK::PandaRuntime STATIC IMPORTED)
set_target_properties(PandaSDK::PandaRuntime PROPERTIES
    IMPORTED_LOCATION "${_PANDA_SDK_LIB_DIR}/${CMAKE_STATIC_LIBRARY_PREFIX}PandaRuntime${CMAKE_STATIC_LIBRARY_SUFFIX}"
    INTERFACE_LINK_LIBRARIES "PandaSDK::PandaSDK;${_PANDA_SDK_SYSTEM}"
    INTERFACE_COMPILE_FEATURES cxx_std_20
)

include("${CMAKE_CURRENT_LIST_DIR}/PandaScripts.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/PandaGame.cmake")
# How the scripts of each language of the package become a part of a target. Each asks for its
# compiler when it is called, not here: a project in one language never meets the tools of another.
file(GLOB _PANDA_SDK_LANGUAGES "${PandaSDK_ROOT}/languages/*/language.cmake")
foreach (_PANDA_SDK_LANGUAGE IN LISTS _PANDA_SDK_LANGUAGES)
    include("${_PANDA_SDK_LANGUAGE}")
endforeach ()
