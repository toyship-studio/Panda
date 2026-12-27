# A game project written in C++ (panda_add_scripts and panda_target_scripts of the SDK call this;
# docs/reference/scripts.md).
#
# The sources are Scripts/<Name>/src/**: the classes derive from Bamboo::Script, publish their
# fields with PANDA_FIELD and name themselves with REGISTER_SCRIPT. The script library of a
# project in C++ is described by its own CMakeLists.txt (the template of this folder), which a
# project is free to extend; an export builds the same sources into the game through here.

function(_panda_cpp_scripts target directory)
    file(GLOB_RECURSE sources CONFIGURE_DEPENDS
        "${directory}/src/*.cpp"
        "${directory}/src/*.cc"
        "${directory}/src/*.cxx"
        "${directory}/src/*.mm"
    )
    file(GLOB_RECURSE headers CONFIGURE_DEPENDS
        "${directory}/src/*.hpp"
        "${directory}/src/*.h"
    )
    if (NOT sources)
        message(STATUS "The project has no C++ sources: ${directory}/src")
    endif ()
    target_sources(${target} PRIVATE ${sources} ${headers})
    panda_scripts_show_sources(${target} "${directory}/src" ${sources} ${headers})
    target_include_directories(${target} PRIVATE "${directory}/src")
    target_compile_features(${target} PRIVATE cxx_std_20)
    target_link_libraries(${target} PRIVATE PandaSDK::PandaSDK)
endfunction()
