cmake_minimum_required(VERSION 3.22)
project(___PROJECTNAME___)

# The scripts of the game are C: every src/**/*.c, built into the library the editor loads. A
# structure described with PANDA_SCRIPT is a script (PandaSDK docs/reference/languages/c.md).
find_package(PandaSDK CONFIG REQUIRED)
panda_add_scripts(___PROJECTNAME___ LANGUAGE c)
