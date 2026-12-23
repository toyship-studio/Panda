# A screen written in Swift (Screen.swift) in a window of its own: the Swift module of PandaUI on
# the backend of GLFW and OpenGL 3.3. Built where both are (-DPANDAUI_BINDINGS=swift with the
# backends). Host.cpp is what the host of an interface written in another language does: it owns
# the window and takes the root view from the language.

include("${PROJECT_SOURCE_DIR}/bindings/swift/PandaUISwift.cmake")

# The Swift sources of the interface. The host is C++ and cannot name a Swift function, so the
# root view it shows is named here: the library gets the C function
# `PUView *hello_swift_make_screen(void)`, which returns makeHelloScreen() of Screen.swift.
pandaui_add_swift_library(PandaUIHelloSwiftScreen
    MODULE_NAME HelloScreen
    SOURCES Screen.swift
    ROOT_VIEWS hello_swift_make_screen=makeHelloScreen
)

# The Swift library brings the module PandaUI, CPandaUI (CPandaUI/Host.hpp) and the Swift runtime.
add_executable(PandaUIHelloSwift Host.cpp)
target_link_libraries(PandaUIHelloSwift PRIVATE PandaUIHelloSwiftScreen PandaUIGlfwOpenGL)
# The fonts are read from the source tree the example was built from: an example is run where it
# is built.
target_compile_definitions(PandaUIHelloSwift PRIVATE PANDAUI_EXAMPLE_FONTS="${CMAKE_CURRENT_SOURCE_DIR}/../fonts")
