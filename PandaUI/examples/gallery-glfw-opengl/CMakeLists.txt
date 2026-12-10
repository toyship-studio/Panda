# The PandaUI gallery in a window of its own, on the backend of GLFW and OpenGL 3.3: a whole
# application on PandaUI without the engine. Main.cpp is what an application of its own starts from.

# stb_image decodes the logo of the Image section and stb_image_write writes the picture of
# --screenshot: one public-domain header each, taken from their repository at a pinned commit (it
# has no tags) and checked by hash. A file that is there with the right hash is not fetched again.
set(PANDAUI_EXAMPLE_STB_COMMIT 6b5799bae8a1fe3792691ef4b72ae26434c3e799)
set(PANDAUI_EXAMPLE_STB_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/stb")
function(pandaui_example_fetch_stb header sha256)
    file(DOWNLOAD
        "https://raw.githubusercontent.com/nothings/stb/${PANDAUI_EXAMPLE_STB_COMMIT}/${header}"
        "${PANDAUI_EXAMPLE_STB_DIRECTORY}/${header}"
        EXPECTED_HASH SHA256=${sha256}
        TLS_VERIFY ON
        STATUS status
    )
    list(GET status 0 code)
    if (NOT code EQUAL 0)
        list(GET status 1 reason)
        file(REMOVE "${PANDAUI_EXAMPLE_STB_DIRECTORY}/${header}")
        message(FATAL_ERROR "${header} was not fetched from github.com/nothings/stb: ${reason}")
    endif ()
endfunction()
pandaui_example_fetch_stb(stb_image.h dfc2aadda6295f67f677587773f25e5bf8c8ad427ed0db7c518525c91e72e020)
pandaui_example_fetch_stb(stb_image_write.h 5d89edc8bffd848f3e138b2a1dbec67aadbed591894bde16ade7c83dc233af9b)

add_executable(PandaUIGalleryGlfwOpenGL Main.cpp)
target_include_directories(PandaUIGalleryGlfwOpenGL SYSTEM PRIVATE "${PANDAUI_EXAMPLE_STB_DIRECTORY}")
target_link_libraries(PandaUIGalleryGlfwOpenGL PRIVATE PandaUIGallery PandaUIGlfwOpenGL)

# The fonts and the image of the gallery are read from the source tree the example was built from:
# an example is run where it is built.
get_target_property(PANDAUI_EXAMPLE_GALLERY_RESOURCES PandaUIGallery PANDAUI_GALLERY_RESOURCE_FOLDER)
target_compile_definitions(PandaUIGalleryGlfwOpenGL PRIVATE
    PANDAUI_EXAMPLE_FONTS="${CMAKE_CURRENT_SOURCE_DIR}/../fonts"
    PANDAUI_EXAMPLE_GALLERY_RESOURCES="${PANDAUI_EXAMPLE_GALLERY_RESOURCES}"
)
