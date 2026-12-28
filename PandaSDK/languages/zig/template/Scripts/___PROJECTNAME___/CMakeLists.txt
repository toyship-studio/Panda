cmake_minimum_required(VERSION 3.24)
project(Scripts)

# The scripts of the project: the library the editor loads, and a part of the exported game.
# .Panda/sdk is a link to the PandaSDK of the editor, which makes it when it opens the project.
include(../../.Panda/sdk/cmake/PandaSDK.cmake)
panda_add_scripts(Scripts)

# A package the scripts use is added in build.zig; a library of the system it needs, here:
# target_link_libraries(Scripts PRIVATE <library>).
