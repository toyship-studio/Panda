# A game project written in Swift (panda_add_scripts of the SDK calls this; context/bindings.md of
# the engine).
#
# The project is a Swift package: Package.swift at its root — where Xcode, SwiftPM and a language
# server of Swift look for one — with the sources of the scripts in Scripts/<Name>/src. SwiftPM
# makes of them a static library named `scripts`, and the build links that, with the C ABI of the
# engine, into the script library of the project or into the game an export builds. Another
# package the scripts use is named in Package.swift: what it is made of and what it comes with —
# libraries, frameworks, resources — is taken as SwiftPM leaves it next to the library.
#
# The engine is a package too (<sdk>/bindings/swift, `Panda`): the modules `Bamboo` — the game
# API, scripts and their fields — and `PandaUI` — the interface — as sources, and the plugin that
# lists the scripts: a class that derives from Script, or from another script of the project, is
# one. The build copies the package into Scripts/<Name>/sdk/, where the Package.swift of the
# project names it. sdk/ is written anew from the SDK the project is built with and is not edited
# or committed.
#
# Needs Swift 6.2 or newer.

function(_panda_swift_scripts target directory)
    get_filename_component(sdk "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../.." ABSOLUTE)
    set(package "${sdk}/bindings/swift")
    if (NOT EXISTS "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/PandaUISwift.cmake" OR NOT EXISTS "${package}/Package.swift")
        message(FATAL_ERROR "The PandaSDK at ${sdk} has the folder of Swift without its package: package it again.")
    endif ()
    # The Package.swift of the project, found as SwiftPM finds one: in the folder or above it.
    set(root "${directory}")
    while (NOT EXISTS "${root}/Package.swift")
        get_filename_component(above "${root}" DIRECTORY)
        if (above STREQUAL root)
            message(FATAL_ERROR
                "The project has no package of its scripts: a Package.swift at the root of the project (above ${directory}).")
        endif ()
        set(root "${above}")
    endwhile ()
    panda_scripts_copy_sdk("${package}" "${directory}/sdk")

    # What a program linked by the C++ compiler needs to hold Swift (PandaUISwiftRuntime), and the
    # platform the build is for, as swiftc is told it; SwiftPM comes with that compiler.
    include("${CMAKE_CURRENT_FUNCTION_LIST_DIR}/PandaUISwift.cmake")
    _pandaui_swift_toolchain()
    _pandaui_swift_platform(platform)
    list(TRANSFORM platform REPLACE "^-target$" "--triple")
    list(TRANSFORM platform REPLACE "^-sdk$" "--sdk")
    get_filename_component(tools "${PANDAUI_SWIFTC}" DIRECTORY)
    find_program(PANDA_SWIFT NAMES swift HINTS "${tools}" DOC "The swift a project written in Swift is built with")
    if (NOT PANDA_SWIFT)
        message(FATAL_ERROR "No swift was found next to ${PANDAUI_SWIFTC}: name it with -DPANDA_SWIFT=<swift>.")
    endif ()

    # SwiftPM has two build systems, and they write into a package where its resources are. With
    # `native` that is the folder of the executable, or else the one they were built in: it serves
    # a game, and the editor. An application of macOS has its files in Resources/, and there a
    # package looks that `swiftbuild`, the build system of Xcode, has built.
    set(build_system native)
    if (PANDA_GAME AND APPLE AND NOT IOS)
        set(build_system swiftbuild)
        set(architecture "${CMAKE_OSX_ARCHITECTURES}")
        if (NOT architecture)
            set(architecture "${CMAKE_SYSTEM_PROCESSOR}")
        endif ()
        set(platform --arch "${architecture}") # told a triple, it builds for both kinds of a Mac
    endif ()
    # It is not told of the SDK Xcode builds with (SDKROOT): it builds for this machine as well —
    # the manifest, the plugin.
    set(work "${CMAKE_CURRENT_BINARY_DIR}/${target}.scripts")
    set(swift_build "${CMAKE_COMMAND}" -E env --unset=SDKROOT "${PANDA_SWIFT}" build
        --package-path "${root}" --scratch-path "${work}/swift" --build-system ${build_system} ${platform})
    # Where SwiftPM puts what it builds: it is asked, the folders are its own.
    foreach (configuration debug release)
        execute_process(
            COMMAND ${swift_build} --configuration ${configuration} --show-bin-path
            OUTPUT_VARIABLE ${configuration} OUTPUT_STRIP_TRAILING_WHITESPACE
            ERROR_VARIABLE error RESULT_VARIABLE failed)
        if (failed)
            message(FATAL_ERROR "SwiftPM does not take the package of the project (${root}/Package.swift):\n${error}")
        endif ()
    endforeach ()
    set(products "$<IF:$<CONFIG:Debug>,${debug},${release}>")

    # Where the program finds the libraries the packages come with: an editor where they were built,
    # a game inside it (PandaGameFiles.cmake).
    set(libraries "${products}")
    if (PANDA_GAME)
        set_property(TARGET ${PANDA_GAME} PROPERTY PANDA_PACKAGES "${products}")
        if (IOS)
            set(libraries "@executable_path/Frameworks")
        elseif (APPLE)
            set(libraries "@executable_path/../Frameworks")
        else ()
            set(libraries "$ORIGIN")
        endif ()
    endif ()

    # SwiftPM knows what of the package has changed: it is asked at every build. What the program is
    # linked with is made of what it leaves (Link.cmake).
    set(library "${work}/libscripts.a")
    set(arguments "${work}/link.rsp")
    add_custom_target(${target}_swift
        COMMAND ${swift_build} --configuration "$<IF:$<CONFIG:Debug>,debug,release>" --product scripts
        COMMAND "${CMAKE_COMMAND}" "-DPRODUCTS=${products}" "-DLIBRARY=${library}" "-DARGUMENTS=${arguments}"
            "-DSYSTEM=${CMAKE_SYSTEM_NAME}" "-DCONFIGURATION=$<CONFIG>" "-DLIBRARIES=${libraries}" "-DAR=${CMAKE_AR}"
            -P "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/Link.cmake"
        BYPRODUCTS "${library}" "${arguments}"
        VERBATIM
        COMMENT "Building the Swift package of ${target}"
    )
    add_dependencies(${target} ${target}_swift)
    target_link_libraries(${target} PRIVATE "${library}" PandaUISwiftRuntime)
    target_link_options(${target} PUBLIC "@${arguments}")
    file(GLOB_RECURSE sources "${directory}/src/*.swift")
    panda_scripts_show_sources(${target} "${directory}/src" ${sources})
    panda_scripts_link_c_api(${target} swift)
endfunction()
