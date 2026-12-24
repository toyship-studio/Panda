# The Rust crate of the game API: `use bamboo::*`. One module is written by the generator of
# PandaUI/bindings/rust from the description of the API, with the runtime it stands on; the
# others are written by hand (crate/): the root of the crate and what a script and its fields
# are in Rust.
#
# The package carries the crates — this one and the one of PandaUI — as sources: a project takes
# them as dependencies by their paths and cargo compiles them with it (languages/rust).

include("${PANDA_UI_DIRECTORY}/bindings/rust/Generate.cmake")

# The game API names types of the interface, so the crate depends on the one of PandaUI — by
# `../pandaui`, as the two lie in a package and in a project. In the tree it is put together
# next to that crate.
get_target_property(pandaui_crate PandaUIRustCrate BINDINGS_RUST_CRATE)
get_filename_component(crates "${pandaui_crate}" DIRECTORY)
pandaui_bindings_rust_crate(BambooRustCrate
    LIBRARY Bamboo
    DESCRIPTION "${BambooApiDescription_FILE}"
    DESCRIBED_BY BambooApiDescription
    CRATE crate
    OUTPUT_DIRECTORY "${crates}/bamboo"
    USES PandaUIRustCrate
)

foreach (crate bamboo=BambooRustCrate pandaui=PandaUIRustCrate)
    string(REGEX REPLACE "=.*$" "" name "${crate}")
    string(REGEX REPLACE "^.*=" "" target "${crate}")
    get_target_property(manifest ${target} BINDINGS_RUST_MANIFEST)
    get_target_property(sources ${target} BINDINGS_RUST_SOURCES)
    panda_sdk_package(DESTINATION bindings/rust/${name} FILES "${manifest}" DEPENDS ${target})
    panda_sdk_package(DESTINATION bindings/rust/${name}/src FILES ${sources} DEPENDS ${target})
endforeach ()
