#pragma once

#include "Panda/Terrain/FloraSettings.hpp"

#include <Rain/Rain.hpp>
#include "Panda/Terrain/TerrainData.hpp"
#include "Panda/Terrain/FloraPoints.hpp"

#include <cstdint>
#include <istream>
#include <ostream>

namespace Panda {

// Binary .terrain format: magic 'PTRN', version, then the data. A single format for the editor
// and the cooked runtime (copied as is). Only the current format version is read — there are no
// migrations.
namespace TerrainSerialization {

    // Header (magic + version); after a successful read the stream is at the data.
    // false — not a .terrain or the format version is not the current one.
    bool readHeader(std::istream &stream);
    // The relief and its maps, then the vegetation — settings (a TerrainFloraDto JSON blob with
    // its length) and the points of its two lists, the trees and the grass (each: count +
    // FloraPoint[count]).
    bool readPayload(
        std::istream &stream, TerrainData &outData, FloraSettings &outFlora, FloraPoints &outTrees,
        FloraPoints &outGrassPoints
    );

    void write(
        std::ostream &stream, const TerrainData &data, const FloraSettings &flora, const FloraPoints &trees,
        const FloraPoints &grassPoints
    );
    // The assets the vegetation of a terrain names (the meshes and the materials of its
    // layers), written into the encoder as the file writes them: AssetKind::encodeReferences.
    void encodeFloraReferences(const FloraSettings &flora, Rain::Encoder &references);

} // namespace TerrainSerialization

} // namespace Panda
