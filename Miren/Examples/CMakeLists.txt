# A turning cube on a window of Fern. Miren takes shader text in the language of the graphics API
# of the build: shaders/ holds the HLSL the cube was written in (Direct3D 11 compiles it as it is)
# and the GLSL and the MSL it was cooked into — by slangc (HLSL to SPIR-V) and SPIRV-Cross, the way
# the engine cooks every shader.

add_executable(MirenCubeExample Cube.cpp)
set_target_properties(MirenCubeExample PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON)
target_link_libraries(MirenCubeExample PRIVATE Miren)
target_compile_definitions(MirenCubeExample PRIVATE MIREN_EXAMPLE_SHADERS="${CMAKE_CURRENT_SOURCE_DIR}/shaders")
