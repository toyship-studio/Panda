# The Rust crate of PandaUI: `use pandaui::*`. One module is written by generate.py from the
# description of the API, with the runtime it stands on; the root of the crate and its manifest
# are written by hand (crate/). The target PandaUIRustCrate puts them together in the build tree.

include("${CMAKE_CURRENT_SOURCE_DIR}/Generate.cmake")

pandaui_bindings_rust_crate(PandaUIRustCrate
    LIBRARY PandaUI
    DESCRIPTION "${PANDAUI_API_DESCRIPTION_FILE}"
    DESCRIBED_BY PandaUIApiDescription
    CRATE crate
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/pandaui"
)
