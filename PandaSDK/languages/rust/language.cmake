# A game project written in Rust (panda_add_scripts and panda_target_scripts of the SDK call
# this; context/bindings.md of the engine).
#
# The scripts are a crate: Scripts/<Name>/Cargo.toml with src/. Cargo builds it as a static
# library named `scripts`, and the build links that into the script library of the project — or
# into the game an export builds — with the C ABI of the engine. A structure that implements
# Script is a script; the root of the crate lists the scripts of the project (`scripts![…]`).
#
# The crates of the SDK — `bamboo` (the game API, scripts and their fields) and `pandaui` (the
# interface) — come as sources. The build copies them into Scripts/<Name>/sdk/, where the
# Cargo.toml of the project names them by path: the manifest holds no path of a machine, and an
# editor with rust-analyzer finds them where cargo does. sdk/ is written anew from the SDK the
# project is built with and is not edited or committed.
#
# The root of a project has a Cargo.toml too: a workspace of one member, the crate of the
# scripts, so that cargo and rust-analyzer work from the folder a project is opened by. Cargo
# reads the profiles and the lock file of a workspace from its root.
#
# Needs cargo: Rust 1.85 or newer, with the standard library of the platform the build is for
# (`rustup target add <target>` for another one than the machine of the build: the message of
# cargo names it).

# The platform the crate is built for, as cargo names it. Nothing: the machine cargo runs on.
function(_panda_rust_target result)
    set(target "")
    if (APPLE)
        set(architecture "${CMAKE_OSX_ARCHITECTURES}")
        if (NOT architecture)
            set(architecture "${CMAKE_HOST_SYSTEM_PROCESSOR}")
        endif ()
        list(LENGTH architecture architectures)
        if (NOT architectures EQUAL 1)
            message(FATAL_ERROR
                "A project written in Rust is built for one architecture, as the libraries of the PandaSDK are; "
                "CMAKE_OSX_ARCHITECTURES is '${CMAKE_OSX_ARCHITECTURES}'.")
        endif ()
        if (architecture STREQUAL "arm64")
            set(architecture aarch64)
        endif ()
        if (CMAKE_SYSTEM_NAME STREQUAL "iOS")
            if (NOT CMAKE_OSX_SYSROOT MATCHES "[Ss]imulator")
                set(target "${architecture}-apple-ios")
            elseif (architecture STREQUAL "aarch64")
                set(target "aarch64-apple-ios-sim")
            else ()
                set(target "${architecture}-apple-ios") # the simulator of an Intel Mac
            endif ()
        elseif (CMAKE_SYSTEM_NAME STREQUAL "Darwin")
            set(target "${architecture}-apple-darwin")
        else ()
            message(FATAL_ERROR "A project written in Rust is built for macOS and iOS of the Apple platforms; this build is for ${CMAKE_SYSTEM_NAME}.")
        endif ()
    elseif (WIN32)
        # The C runtime of the compiler the game is linked by: a library of the other one is not linked with it.
        set(architecture x86_64)
        if ("${CMAKE_VS_PLATFORM_NAME}" STREQUAL "ARM64" OR "${CMAKE_SYSTEM_PROCESSOR}" MATCHES "^(ARM64|arm64|aarch64)$")
            set(architecture aarch64)
        endif ()
        if (MINGW)
            set(target "${architecture}-pc-windows-gnu")
        else ()
            set(target "${architecture}-pc-windows-msvc")
        endif ()
    elseif (CMAKE_CROSSCOMPILING)
        string(TOLOWER "${CMAKE_SYSTEM_PROCESSOR}" architecture)
        if (architecture MATCHES "^(arm64|aarch64)$")
            set(architecture aarch64)
        endif ()
        set(target "${architecture}-unknown-linux-gnu")
    endif ()
    set(${result} "${target}" PARENT_SCOPE)
endfunction()

function(_panda_rust_scripts target directory)
    get_filename_component(sdk "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../.." ABSOLUTE)
    set(crates "${sdk}/bindings/rust")
    if (NOT EXISTS "${crates}/bamboo/Cargo.toml" OR NOT EXISTS "${crates}/pandaui/Cargo.toml")
        message(FATAL_ERROR "The PandaSDK at ${sdk} has the folder of Rust without its crates: package it again.")
    endif ()
    if (NOT EXISTS "${directory}/Cargo.toml")
        message(FATAL_ERROR "The project has no crate of scripts: ${directory}/Cargo.toml")
    endif ()
    # Where rustup puts cargo: in the home folder, or — the rustup of Homebrew, whose formula is
    # linked into no bin folder — in its own.
    find_program(PANDA_CARGO NAMES cargo
        HINTS "$ENV{CARGO_HOME}/bin" "$ENV{HOME}/.cargo/bin" "$ENV{USERPROFILE}/.cargo/bin"
            /opt/homebrew/opt/rustup/bin /usr/local/opt/rustup/bin
        DOC "The cargo a project written in Rust is built with")
    if (NOT PANDA_CARGO)
        message(FATAL_ERROR
            "The project is written in Rust, and no cargo was found. Install Rust (rustup.rs) or name cargo with "
            "-DPANDA_CARGO=<cargo>.")
    endif ()
    _panda_rust_target(platform)

    # The crates of the SDK next to the sources of the project. A file is written only when it
    # differs, so cargo compiles the crates again when the SDK has changed and not otherwise; a
    # change of the SDK configures the build again.
    foreach (crate bamboo pandaui)
        file(GLOB_RECURSE files RELATIVE "${crates}/${crate}" "${crates}/${crate}/*")
        foreach (file IN LISTS files)
            configure_file("${crates}/${crate}/${file}" "${directory}/sdk/${crate}/${file}" COPYONLY)
        endforeach ()
        # What an older SDK had and this one does not.
        file(GLOB_RECURSE there RELATIVE "${directory}/sdk/${crate}" "${directory}/sdk/${crate}/*")
        foreach (file IN LISTS there)
            if (NOT file IN_LIST files AND NOT file STREQUAL "Cargo.lock" AND NOT file MATCHES "^target/")
                file(REMOVE "${directory}/sdk/${crate}/${file}")
            endif ()
        endforeach ()
    endforeach ()

    set(work "${CMAKE_CURRENT_BINARY_DIR}/${target}.scripts")
    set(name "${CMAKE_STATIC_LIBRARY_PREFIX}scripts${CMAKE_STATIC_LIBRARY_SUFFIX}")
    set(library "${work}/${name}")
    set(environment "")
    # The compiler next to cargo, whatever the PATH of the build is.
    get_filename_component(tools "${PANDA_CARGO}" DIRECTORY)
    if (EXISTS "${tools}/rustc${CMAKE_EXECUTABLE_SUFFIX}")
        list(APPEND environment "RUSTC=${tools}/rustc${CMAKE_EXECUTABLE_SUFFIX}")
    endif ()
    if (APPLE AND CMAKE_OSX_DEPLOYMENT_TARGET)
        if (CMAKE_SYSTEM_NAME STREQUAL "iOS")
            list(APPEND environment "IPHONEOS_DEPLOYMENT_TARGET=${CMAKE_OSX_DEPLOYMENT_TARGET}")
        else ()
            list(APPEND environment "MACOSX_DEPLOYMENT_TARGET=${CMAKE_OSX_DEPLOYMENT_TARGET}")
        endif ()
    endif ()
    # Where cargo puts the library: under the name of the platform when it is told one.
    set(machine "")
    set(made "${work}/cargo")
    if (platform)
        set(machine --target "${platform}")
        string(APPEND made "/${platform}")
    endif ()
    # Cargo knows what of the crate has changed: it is asked at every build, and the library is
    # linked again when cargo has made another one.
    add_custom_target(${target}_rust
        # Cargo is not given the job server of a make that runs this: make closes it to a command.
        COMMAND "${CMAKE_COMMAND}" -E env --unset=MAKEFLAGS --unset=MFLAGS ${environment}
            "${PANDA_CARGO}" build --lib
                --manifest-path "${directory}/Cargo.toml"
                --target-dir "${work}/cargo"
                --profile "$<IF:$<CONFIG:Debug>,dev,release>"
                ${machine}
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${made}/$<IF:$<CONFIG:Debug>,debug,release>/${name}" "${library}"
        BYPRODUCTS "${library}"
        WORKING_DIRECTORY "${directory}"
        VERBATIM
        COMMENT "Building the Rust crate of ${target}"
    )
    add_dependencies(${target} ${target}_rust)
    target_link_libraries(${target} PRIVATE "${library}")
    # What the standard library of Rust is linked with (`rustc --print native-static-libs`).
    if (WIN32)
        target_link_libraries(${target} PRIVATE kernel32 advapi32 bcrypt ntdll userenv ws2_32 dbghelp synchronization)
    elseif (NOT APPLE)
        target_link_libraries(${target} PRIVATE gcc_s util rt pthread m dl c)
    endif ()
    file(GLOB_RECURSE sources "${directory}/src/*.rs")
    panda_scripts_show_sources(${target} "${directory}/src" ${sources})
    panda_scripts_link_c_api(${target} rust)
endfunction()
