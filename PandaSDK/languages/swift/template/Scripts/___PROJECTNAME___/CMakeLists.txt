cmake_minimum_required(VERSION 3.22)
project(___PROJECTNAME___)

# The scripts of the game are Swift: every src/**/*.swift, built into the library the editor
# loads. A class that derives from Script is a script (PandaSDK docs/reference/languages/swift.md).
find_package(PandaSDK CONFIG REQUIRED)
panda_add_scripts(___PROJECTNAME___ LANGUAGE swift)
