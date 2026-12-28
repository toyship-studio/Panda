cmake_minimum_required(VERSION 3.24)
project("___PROJECTNAME___" C CXX)

# The game as it ships: main.cpp, the scripts of the project and the engine in one executable, with
# the data the editor cooks for it (.Panda/sdk/docs/reference/export.md).
#
# The bundle identifier and the team are for Apple platforms. The team — the Team ID of the Apple
# account (Xcode → Settings → Accounts) — signs a build for a device; a Mac build and a simulator
# build need none. Both may be chosen in Xcode instead (Signing & Capabilities of the project an
# export makes): what is chosen there stays as long as the build folder does.
include(../.Panda/sdk/cmake/PandaSDK.cmake)
panda_add_game(Game
    BUNDLE_IDENTIFIER "___BUNDLE_IDENTIFIER___"
    DEVELOPMENT_TEAM ""
)

# Game is an ordinary target of CMake: a source, a define, a setting of Xcode is added to it here. A
# library of the scripts is added to the scripts.
