# The Rust crate of a library from the description of its API: the step of a build that makes
# bindings (PandaUI's own, bindings/rust/CMakeLists.txt; those of a library that stands on it).
#
#   pandaui_bindings_rust_crate(<target>
#       LIBRARY <name>                    the library: PandaUI
#       DESCRIPTION <file>                the description of the API
#       DESCRIBED_BY <target>             what makes it
#       CRATE <dir>                       the crate written by hand: Cargo.toml and src/*.rs
#       OUTPUT_DIRECTORY <dir>            where the whole crate is put together
#       [USES <target>...]                the crates of this tree its Cargo.toml depends on by
#                                         `../<name>`: put together in the same folder, as a
#                                         package carries them, and before this one is compiled
#   )
#
# <target> puts the crate together in <dir>: the sources written by hand and, next to them,
# src/generated.rs and src/runtime.rs. Its properties name what a package takes:
# BINDINGS_RUST_CRATE (the folder), BINDINGS_RUST_MANIFEST (its Cargo.toml) and
# BINDINGS_RUST_SOURCES (the files of its src/). A program takes the crate as a dependency by
# its path and is linked with the library of the C ABI.
#
# Where cargo is found the crate is compiled (`cargo check`) as a part of the target: sources
# that do not compile are not handed on. Without cargo they are written and not compiled.

include_guard(GLOBAL)

function(pandaui_bindings_rust_crate target)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "LIBRARY;DESCRIPTION;DESCRIBED_BY;CRATE;OUTPUT_DIRECTORY" "USES")
    if (NOT arg_LIBRARY OR NOT arg_DESCRIPTION OR NOT arg_DESCRIBED_BY OR NOT arg_CRATE OR NOT arg_OUTPUT_DIRECTORY)
        message(FATAL_ERROR "pandaui_bindings_rust_crate(${target}): LIBRARY, DESCRIPTION, DESCRIBED_BY, CRATE and OUTPUT_DIRECTORY are required")
    endif ()
    find_package(Python3 3.8 REQUIRED COMPONENTS Interpreter)
    get_filename_component(crate "${arg_CRATE}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
    if (NOT EXISTS "${crate}/Cargo.toml")
        message(FATAL_ERROR "pandaui_bindings_rust_crate(${target}): ${crate} has no Cargo.toml")
    endif ()
    set(output "${arg_OUTPUT_DIRECTORY}")
    get_filename_component(folder "${output}" DIRECTORY)
    set(used "")
    foreach (crate_target IN LISTS arg_USES)
        get_target_property(used_crate ${crate_target} BINDINGS_RUST_CRATE)
        get_target_property(used_manifest ${crate_target} BINDINGS_RUST_MANIFEST)
        get_target_property(used_sources ${crate_target} BINDINGS_RUST_SOURCES)
        get_filename_component(used_folder "${used_crate}" DIRECTORY)
        if (NOT used_crate OR NOT used_folder STREQUAL folder)
            message(FATAL_ERROR
                "pandaui_bindings_rust_crate(${target}): the crate of ${crate_target} (${used_crate}) is named by "
                "`../<name>`, so it lies next to this one: give OUTPUT_DIRECTORY a folder of ${used_folder}.")
        endif ()
        list(APPEND used "${used_manifest}" ${used_sources})
    endforeach ()
    set(generated "${output}/src/generated.rs" "${output}/src/runtime.rs")
    add_custom_command(
        OUTPUT ${generated}
        COMMAND Python3::Interpreter "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/generate.py"
            --description "${arg_DESCRIPTION}"
            --output "${output}/src/generated.rs"
            --runtime "${output}/src/runtime.rs"
        DEPENDS
            "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/generate.py"
            "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/runtime.rs.in"
            "${arg_DESCRIPTION}"
            ${arg_DESCRIBED_BY}
        VERBATIM
        COMMENT "Writing the Rust crate of ${arg_LIBRARY}"
    )
    set(manifest "${output}/Cargo.toml")
    add_custom_command(
        OUTPUT "${manifest}"
        COMMAND "${CMAKE_COMMAND}" -E copy "${crate}/Cargo.toml" "${manifest}"
        DEPENDS "${crate}/Cargo.toml"
        VERBATIM
    )
    set(sources ${generated})
    file(GLOB written CONFIGURE_DEPENDS "${crate}/src/*.rs")
    foreach (source IN LISTS written)
        get_filename_component(name "${source}" NAME)
        add_custom_command(
            OUTPUT "${output}/src/${name}"
            COMMAND "${CMAKE_COMMAND}" -E copy "${source}" "${output}/src/${name}"
            DEPENDS "${source}"
            VERBATIM
        )
        list(APPEND sources "${output}/src/${name}")
    endforeach ()

    set(checked "")
    # Where rustup puts cargo: in the home folder, or — the rustup of Homebrew, whose formula is
    # linked into no bin folder — in its own.
    find_program(PANDAUI_CARGO NAMES cargo
        HINTS "$ENV{CARGO_HOME}/bin" "$ENV{HOME}/.cargo/bin" "$ENV{USERPROFILE}/.cargo/bin"
            /opt/homebrew/opt/rustup/bin /usr/local/opt/rustup/bin
        DOC "The cargo the Rust crates of the bindings are compiled with")
    if (PANDAUI_CARGO)
        # The compiler next to cargo, whatever the PATH of the build is.
        set(environment "")
        get_filename_component(tools "${PANDAUI_CARGO}" DIRECTORY)
        if (EXISTS "${tools}/rustc${CMAKE_EXECUTABLE_SUFFIX}")
            set(environment "RUSTC=${tools}/rustc${CMAKE_EXECUTABLE_SUFFIX}")
        endif ()
        set(checked "${output}.checked")
        add_custom_command(
            OUTPUT "${checked}"
            # Cargo is not given the job server of a make that runs this: make closes it to a command.
            COMMAND "${CMAKE_COMMAND}" -E env --unset=MAKEFLAGS --unset=MFLAGS ${environment}
                "${PANDAUI_CARGO}" check --quiet --offline --manifest-path "${manifest}" --target-dir "${output}.cargo"
            COMMAND "${CMAKE_COMMAND}" -E touch "${checked}"
            DEPENDS "${manifest}" ${sources} ${used} ${arg_USES}
            VERBATIM
            COMMENT "Compiling the Rust crate of ${arg_LIBRARY}"
        )
    else ()
        message(STATUS "The Rust crate of ${arg_LIBRARY} is written and not compiled here: no cargo was found.")
    endif ()

    add_custom_target(${target} ALL DEPENDS "${manifest}" ${sources} ${checked})
    if (arg_USES)
        add_dependencies(${target} ${arg_USES})
    endif ()
    set_target_properties(${target} PROPERTIES
        BINDINGS_RUST_CRATE "${output}"
        BINDINGS_RUST_MANIFEST "${manifest}"
        BINDINGS_RUST_SOURCES "${sources}"
    )
endfunction()
