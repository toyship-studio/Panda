# A game project written in Zig (panda_add_scripts of the SDK calls this; context/bindings.md of the
# engine).
#
# The project is a Zig package: build.zig at its root — where `zig build` and a Zig language
# server look for one — with the sources of the scripts in Scripts/<Name>/src. `zig build` makes
# of them a static library named `scripts`, and the build links that into the script library of
# the project — or into the game an export builds — with the C ABI of the engine. A structure
# that `scripts` of src/root.zig lists is a script (panda.zig and library.zig of this folder).
#
# Zig reads the C headers of the SDK itself: the game API and the interface are the C form of
# them (`panda.c`), and the language has no generator of bindings. What the build.zig of a
# project calls — the build of the scripts with the SDK — is written into Scripts/<Name>/sdk/:
# panda_build.zig from panda_build.zig.in of this folder, with the place of the SDK in it, and
# next to it panda.zig, library.zig and panda.h. So the files of a project name no path of a
# machine, and the whole package is in the folder of the project, where a Zig language server
# resolves the module of the engine and the API behind it (it does not for a module outside of
# the package). sdk/ is written anew from the SDK the project is built with and is not edited
# or committed.
#
# Needs zig 0.17: the language changes between its versions, and this folder is written for that
# one. Zig builds for any platform of the engine from any machine.

function(_panda_zig_scripts target directory)
    get_filename_component(sdk "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../.." ABSOLUTE)
    # The build.zig of the project, found as zig finds one: in the folder or above it.
    set(root "${directory}")
    while (NOT EXISTS "${root}/build.zig")
        get_filename_component(above "${root}" DIRECTORY)
        if (above STREQUAL root)
            message(FATAL_ERROR
                "The project has no build of its scripts: a build.zig at the root of the project (above ${directory}).")
        endif ()
        set(root "${above}")
    endwhile ()
    find_program(PANDA_ZIG NAMES zig
        HINTS "$ENV{HOME}/.local/bin"
        DOC "The zig a project written in Zig is built with")
    if (NOT PANDA_ZIG)
        message(FATAL_ERROR
            "The project is written in Zig, and no zig was found. Install Zig 0.17 (ziglang.org) or name it with "
            "-DPANDA_ZIG=<zig>.")
    endif ()
    execute_process(COMMAND "${PANDA_ZIG}" version
        OUTPUT_VARIABLE version OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET RESULT_VARIABLE failed)
    if (failed OR NOT version MATCHES "^0\\.17\\.")
        message(FATAL_ERROR
            "A project written in Zig is built with Zig 0.17, and ${PANDA_ZIG} is '${version}'. The language changes "
            "between its versions; this PandaSDK is written for that one.")
    endif ()
    # The Zig of this SDK, inside the package of the project: the build of the scripts the
    # build.zig of the project imports (with the place of the SDK and of the scripts in it), the
    # module `panda`, the root of the library and the headers Zig translates. Each is written
    # only when it differs.
    set(PANDA_ZIG_SDK "${sdk}")
    file(RELATIVE_PATH PANDA_ZIG_FOLDER "${root}" "${directory}")
    if (PANDA_ZIG_FOLDER)
        string(APPEND PANDA_ZIG_FOLDER "/")
    endif ()
    configure_file("${CMAKE_CURRENT_FUNCTION_LIST_DIR}/panda_build.zig.in" "${directory}/sdk/panda_build.zig" @ONLY)
    foreach (file panda.zig library.zig panda.h)
        configure_file("${CMAKE_CURRENT_FUNCTION_LIST_DIR}/${file}" "${directory}/sdk/${file}" COPYONLY)
    endforeach ()

    # The platform the scripts are built for, as zig names it, where it is not what zig takes
    # by itself: an Apple platform with the version the game is linked for, Windows with the C
    # runtime of the compiler, another machine than the one of the build.
    set(machine "")
    set(shell "")
    if (APPLE)
        set(processor "${CMAKE_OSX_ARCHITECTURES}")
        if (NOT processor)
            set(processor "${CMAKE_HOST_SYSTEM_PROCESSOR}")
        endif ()
        list(LENGTH processor processors)
        if (NOT processors EQUAL 1)
            message(FATAL_ERROR
                "A project written in Zig is built for one architecture, as the libraries of the PandaSDK are; "
                "CMAKE_OSX_ARCHITECTURES is '${CMAKE_OSX_ARCHITECTURES}'.")
        endif ()
        if (processor STREQUAL "arm64")
            set(processor aarch64)
        endif ()
        set(version "")
        if (CMAKE_OSX_DEPLOYMENT_TARGET)
            set(version ".${CMAKE_OSX_DEPLOYMENT_TARGET}")
        endif ()
        if (CMAKE_SYSTEM_NAME STREQUAL "iOS")
            # One project of Xcode is built for a device and for the simulator, and only the build knows for
            # which: the end of its name is in the environment, "-simulator" or nothing.
            set(shell sh -c "exec \"$@\" -Dtarget=${processor}-ios${version}$LLVM_TARGET_TRIPLE_SUFFIX" sh)
        elseif (CMAKE_SYSTEM_NAME STREQUAL "Darwin")
            if (version OR NOT processor STREQUAL "${CMAKE_HOST_SYSTEM_PROCESSOR}")
                set(machine "-Dtarget=${processor}-macos${version}")
            endif ()
        else ()
            message(FATAL_ERROR "A project written in Zig is built for macOS and iOS of the Apple platforms; this build is for ${CMAKE_SYSTEM_NAME}.")
        endif ()
    else ()
        string(TOLOWER "${CMAKE_SYSTEM_PROCESSOR}" processor)
        if ("${CMAKE_VS_PLATFORM_NAME}" STREQUAL "ARM64" OR processor MATCHES "^(arm64|aarch64)$")
            set(processor aarch64)
        elseif (WIN32 OR processor MATCHES "^(amd64|x86_64|x64)$")
            set(processor x86_64)
        endif ()
        if (MINGW)
            set(machine "-Dtarget=${processor}-windows-gnu")
        elseif (WIN32)
            set(machine "-Dtarget=${processor}-windows-msvc")
        elseif (CMAKE_CROSSCOMPILING)
            set(machine "-Dtarget=${processor}-linux-gnu")
        endif ()
    endif ()

    set(work "${CMAKE_CURRENT_BINARY_DIR}/${target}.scripts")
    # As zig names a static library on the platform.
    if (WIN32)
        set(library "${work}/zig/lib/scripts.lib")
    else ()
        set(library "${work}/zig/lib/libscripts.a")
    endif ()
    # Zig knows what of the sources has changed: it is asked at every build, and the library is
    # linked again when zig has made another one.
    add_custom_target(${target}_zig
        COMMAND ${shell} "${PANDA_ZIG}" build
            --build-file "${root}/build.zig"
            --prefix "${work}/zig"
            --cache-dir "${work}/zig-cache"
            "-Doptimize=$<IF:$<CONFIG:Debug>,debug,fast>"
            ${machine}
            --error-style minimal
            --summary none
        BYPRODUCTS "${library}"
        WORKING_DIRECTORY "${root}"
        VERBATIM
        COMMENT "Building the Zig scripts of ${target}"
    )
    add_dependencies(${target} ${target}_zig)
    target_link_libraries(${target} PRIVATE "${library}")
    # The standard library of Zig calls Windows below the libraries a program is linked with
    # by default. On the other platforms it calls the C library; what it needs of the compiler
    # runtime is in the library itself (panda_build.zig.in).
    if (WIN32)
        target_link_libraries(${target} PRIVATE ntdll)
    endif ()
    file(GLOB_RECURSE sources "${directory}/src/*.zig")
    panda_scripts_show_sources(${target} "${directory}/src" ${sources})
    panda_scripts_link_c_api(${target})
endfunction()
