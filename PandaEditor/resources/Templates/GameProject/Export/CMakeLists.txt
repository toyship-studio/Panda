cmake_minimum_required(VERSION 3.22)
project("___PROJECTNAME___" C CXX)

# The game as it ships: the engine, the modules and the scripts of the project in one executable,
# with the data the editor cooks next to it (PandaSDK docs/reference/export.md). Its main() is in
# EntryPoint/ and calls startApp() of App/.
#
# The bundle identifier and the team are for Apple platforms. The team — the Team ID of the Apple
# account (Xcode → Settings → Accounts) — signs a build for a device; a Mac build and a simulator
# build need none. Both may be chosen in Xcode instead (Signing & Capabilities of the project an
# export makes): what is chosen there stays as long as the build folder does.
find_package(PandaSDK CONFIG REQUIRED)
panda_add_game(Game
    BUNDLE_IDENTIFIER "___BUNDLE_IDENTIFIER___"
    DEVELOPMENT_TEAM ""
)

# Game is an ordinary target of CMake: a library of the entry point, a define, a setting of Xcode
# is added to it here. A library of the scripts is added to the scripts.
