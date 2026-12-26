# A game project written in C (panda_add_scripts and panda_target_scripts of the SDK call this;
# context/bindings.md of the engine).
#
# The sources are Scripts/<Name>/src/**/*.c, C11. A script is a structure described with
# PANDA_SCRIPT (include/PandaScript.h of this folder); the game API is CBamboo/CBamboo.h and the
# interface CPandaUI/CPandaUI.h. The build lists the PANDA_SCRIPT classes of the sources, and the
# engine learns of them when it takes the library.

function(_panda_c_scripts target directory)
    if (NOT CMAKE_C_COMPILER)
        message(FATAL_ERROR
            "The project is written in C, and the build has no C compiler: write project(<name>) without a list of "
            "languages, or with C in it.")
    endif ()
    file(GLOB_RECURSE sources CONFIGURE_DEPENDS "${directory}/src/*.c")
    file(GLOB_RECURSE headers CONFIGURE_DEPENDS "${directory}/src/*.h")
    if (NOT sources)
        message(FATAL_ERROR "The project has no C sources: ${directory}/src/*.c")
    endif ()
    # The script classes of the sources, listed anew when a source changes.
    set(work "${CMAKE_CURRENT_BINARY_DIR}/${target}.scripts")
    set(list "${work}/Scripts.c")
    string(REPLACE ";" "\n" lines "${sources};${headers}")
    file(GENERATE OUTPUT "${work}/sources.txt" CONTENT "${lines}\n")
    add_custom_command(
        OUTPUT "${list}"
        COMMAND "${CMAKE_COMMAND}" "-DSOURCES=${work}/sources.txt" "-DOUTPUT=${list}"
            -P "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/Scripts.cmake"
        DEPENDS ${sources} ${headers} "${work}/sources.txt" "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/Scripts.cmake"
        VERBATIM
        COMMENT "Listing the script classes of ${target}"
    )
    target_sources(${target} PRIVATE ${sources} ${headers} "${list}" "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/PandaScript.c")
    panda_scripts_show_sources(${target} "${directory}/src" ${sources} ${headers})
    target_include_directories(${target} PRIVATE "${directory}/src" "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/include")
    set_target_properties(${target} PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON)
    panda_scripts_link_c_api(${target} c)
endfunction()
