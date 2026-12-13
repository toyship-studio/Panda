#include "Panda/Terrain/TerrainSerialization.hpp"

#include "Panda/Terrain/TerrainDtos.hpp"

#include <Rain/Coders/JsonDecoder.hpp>
#include <Rain/Coders/JsonEncoder.hpp>

#include <algorithm>
#include <sstream>

namespace Panda {

namespace TerrainSerialization {

    namespace {

        constexpr uint32_t TERRAIN_MAGIC = 0x4E525450; // 'PTRN'
        // ONLY the current version is read: a layout change = a bump, files of previous
        // versions do not open — there are no migrations on purpose.
        constexpr uint32_t TERRAIN_VERSION = 8;
        constexpr uint32_t MAX_FLORA_JSON = 16u * 1024 * 1024; // ceiling against a garbage size
        constexpr uint32_t MAX_POINTS = 16u * 1024 * 1024;     // of one list
        static_assert(sizeof(FloraPoint) == 20, "FloraPoint is written to .terrain as is");

        template<typename T>
        void writeValue(std::ostream &stream, const T &value) {
            stream.write(reinterpret_cast<const char *>(&value), sizeof(T));
        }

        template<typename T>
        bool readValue(std::istream &stream, T &value) {
            stream.read(reinterpret_cast<char *>(&value), sizeof(T));
            return stream.good();
        }

        void writeHeader(std::ostream &stream) {
            writeValue(stream, TERRAIN_MAGIC);
            writeValue(stream, TERRAIN_VERSION);
        }

        // The points of a list — a dense POD array (FloraPoint: 4 float + uint32).
        void writePoints(std::ostream &stream, const FloraPoints &points) {
            const std::vector<FloraPoint> flat = points.flatten();
            writeValue(stream, static_cast<uint32_t>(flat.size()));
            stream.write(
                reinterpret_cast<const char *>(flat.data()), static_cast<std::streamsize>(flat.size() * sizeof(FloraPoint))
            );
        }

        bool readPoints(std::istream &stream, FloraPoints &outPoints) {
            uint32_t count = 0;
            if (!readValue(stream, count) || count > MAX_POINTS) { return false; }
            std::vector<FloraPoint> flat(count);
            stream.read(reinterpret_cast<char *>(flat.data()), static_cast<std::streamsize>(count) * sizeof(FloraPoint));
            if (count > 0 && !stream.good()) { return false; }
            outPoints.assign(flat);
            return true;
        }

        TerrainFloraDto floraToDto(const FloraSettings &flora) {
            TerrainFloraDto dto;
            for (const GrassLayer &layer : flora.grass) {
                GrassLayerDto layerDto;
                layerDto.id = layer.id;
                layerDto.name = layer.name;
                layerDto.enabled = layer.enabled;
                layerDto.kind = static_cast<uint32_t>(layer.kind);
                layerDto.placement = static_cast<uint32_t>(layer.placement);
                layerDto.maskChannel = layer.maskChannel;
                layerDto.density = layer.density;
                layerDto.spacing = layer.spacing;
                layerDto.soilLayer = layer.soilLayer;
                layerDto.minHeight = layer.minHeight;
                layerDto.maxHeight = layer.maxHeight;
                layerDto.maxSlopeDeg = layer.maxSlopeDeg;
                layerDto.noiseCoverage = layer.noiseCoverage;
                layerDto.scaleMin = layer.scaleMin;
                layerDto.scaleMax = layer.scaleMax;
                layerDto.windInfluence = layer.windInfluence;
                layerDto.brownian = layer.brownian;
                layerDto.mesh = layer.mesh.getId();
                layerDto.meshMaterial = layer.meshMaterial.getId();
                layerDto.castShadows = layer.castShadows;
                layerDto.grain.root = layer.grain.root;
                layerDto.grain.tip = layer.grain.tip;
                layerDto.grain.extra = layer.grain.extra;
                layerDto.grain.extraShare = layer.grain.extraShare;
                layerDto.grain.coverage = layer.grain.coverage;
                layerDto.grain.brightness = layer.grain.brightness;
                dto.grass.push_back(std::move(layerDto));
            }
            for (const TreeLayer &layer : flora.trees) {
                TreeLayerDto layerDto;
                layerDto.id = layer.id;
                layerDto.name = layer.name;
                layerDto.enabled = layer.enabled;
                layerDto.mesh = layer.mesh.getId();
                layerDto.meshMaterial = layer.meshMaterial.getId();
                layerDto.prefab = layer.prefab.getId();
                layerDto.imposter = layer.imposter;
                layerDto.canopyDensity = layer.canopyDensity;
                layerDto.scaleMin = layer.scaleMin;
                layerDto.scaleMax = layer.scaleMax;
                dto.trees.push_back(std::move(layerDto));
            }
            return dto;
        }

        FloraSettings floraFromDto(const TerrainFloraDto &dto) {
            FloraSettings flora;
            for (const GrassLayerDto &layerDto : dto.grass) {
                GrassLayer layer;
                layer.id = layerDto.id;
                layer.name = layerDto.name;
                layer.enabled = layerDto.enabled;
                layer.kind = static_cast<GrassKind>(
                    std::min(layerDto.kind, static_cast<uint32_t>(GrassKind::Mesh))
                );
                layer.placement = static_cast<GrassPlacement>(
                    std::min(layerDto.placement, static_cast<uint32_t>(GrassPlacement::Points))
                );
                layer.maskChannel = std::min(layerDto.maskChannel, TerrainData::FLORA_MASK_CHANNELS - 1);
                layer.density = layerDto.density;
                layer.spacing = layerDto.spacing;
                layer.soilLayer = layerDto.soilLayer;
                layer.minHeight = layerDto.minHeight;
                layer.maxHeight = layerDto.maxHeight;
                layer.maxSlopeDeg = layerDto.maxSlopeDeg;
                layer.noiseCoverage = layerDto.noiseCoverage;
                layer.scaleMin = layerDto.scaleMin;
                layer.scaleMax = layerDto.scaleMax;
                layer.windInfluence = layerDto.windInfluence;
                layer.brownian = layerDto.brownian;
                layer.mesh = AssetRef<Asset>(layerDto.mesh);
                layer.meshMaterial = AssetRef<Asset>(layerDto.meshMaterial);
                layer.castShadows = layerDto.castShadows;
                layer.grain.root = layerDto.grain.root;
                layer.grain.tip = layerDto.grain.tip;
                layer.grain.extra = layerDto.grain.extra;
                layer.grain.extraShare = layerDto.grain.extraShare;
                layer.grain.coverage = layerDto.grain.coverage;
                layer.grain.brightness = layerDto.grain.brightness;
                flora.grass.push_back(std::move(layer));
            }
            // The id of a layer is what its points and its scattering pattern go by: a file
            // written without one (by hand, by a tool) gets them here — a layer is never
            // without an id of its own.
            uint32_t maxId = 0;
            for (const GrassLayer &layer : flora.grass) { maxId = std::max(maxId, layer.id); }
            for (size_t i = 0; i < flora.grass.size(); i++) {
                bool taken = flora.grass[i].id == 0;
                for (size_t other = 0; other < i && !taken; other++) {
                    taken = flora.grass[other].id == flora.grass[i].id;
                }
                if (taken) { flora.grass[i].id = ++maxId; }
            }
            for (const TreeLayerDto &layerDto : dto.trees) {
                TreeLayer layer;
                layer.id = layerDto.id;
                layer.name = layerDto.name;
                layer.enabled = layerDto.enabled;
                layer.mesh = AssetRef<Asset>(layerDto.mesh);
                layer.meshMaterial = AssetRef<Asset>(layerDto.meshMaterial);
                layer.prefab = AssetRef<Asset>(layerDto.prefab);
                layer.imposter = layerDto.imposter;
                layer.canopyDensity = layerDto.canopyDensity;
                layer.scaleMin = layerDto.scaleMin;
                layer.scaleMax = layerDto.scaleMax;
                flora.trees.push_back(std::move(layer));
            }
            return flora;
        }

    } // namespace

    bool readHeader(std::istream &stream) {
        uint32_t magic = 0, version = 0;
        if (!readValue(stream, magic) || magic != TERRAIN_MAGIC) { return false; }
        return readValue(stream, version) && version == TERRAIN_VERSION;
    }

    bool readPayload(
        std::istream &stream, TerrainData &outData, FloraSettings &outFlora, FloraPoints &outTrees,
        FloraPoints &outGrassPoints
    ) {
        TerrainData data;
        if (!readValue(stream, data.cellsX) || !readValue(stream, data.cellsZ) ||
            !readValue(stream, data.cellSize)) {
            return false;
        }
        // The ceiling of the grid comes from the data itself: the write path cannot create an
        // asset that the read path would reject.
        if (data.cellsX == 0 || data.cellsZ == 0 || data.cellsX > TerrainData::MAX_CELLS ||
            data.cellsZ > TerrainData::MAX_CELLS || data.cellSize <= 0.f) {
            return false;
        }
        // Heights are uint16 (the quantum is TerrainData::HEIGHT_QUANTUM), the layer and flora
        // maps are on their own, coarser grids (layerShift/floraShift).
        if (!readValue(stream, data.layerShift) || !readValue(stream, data.floraShift)) {
            return false;
        }
        if (data.layerShift > TerrainData::MAX_MAP_SHIFT ||
            data.floraShift > TerrainData::MAX_MAP_SHIFT) {
            return false;
        }
        const size_t count = static_cast<size_t>(data.vertexCountX()) * data.vertexCountZ();
        const size_t layerCount =
            static_cast<size_t>(data.layerCountX()) * data.layerCountZ() * TerrainData::LAYER_COUNT;
        const size_t floraCount = static_cast<size_t>(data.floraCountX()) * data.floraCountZ() *
                                  TerrainData::FLORA_MASK_CHANNELS;
        data.heights.resize(count);
        stream.read(reinterpret_cast<char *>(data.heights.data()), count * sizeof(uint16_t));
        if (!stream.good()) { return false; }
        data.layers.resize(layerCount);
        stream.read(reinterpret_cast<char *>(data.layers.data()), layerCount);
        if (!stream.good()) { return false; }
        // The shares of a node are a whole (255): the brush and the shader count on it. A node
        // written otherwise is brought to it, an empty one is layer 1.
        for (size_t node = 0; node < layerCount; node += TerrainData::LAYER_COUNT) {
            uint8_t *shares = &data.layers[node];
            int sum = 0;
            for (uint32_t i = 0; i < TerrainData::LAYER_COUNT; i++) { sum += shares[i]; }
            if (sum == 255) { continue; }
            int given = 0;
            for (uint32_t i = 1; i < TerrainData::LAYER_COUNT; i++) {
                shares[i] = sum > 0 ? static_cast<uint8_t>(static_cast<int>(shares[i]) * 255 / sum) : 0;
                given += shares[i];
            }
            shares[0] = static_cast<uint8_t>(255 - given);
        }
        data.floraMask.resize(floraCount);
        stream.read(reinterpret_cast<char *>(data.floraMask.data()), floraCount);
        if (!stream.good()) { return false; }
        FloraSettings flora;
        uint32_t jsonSize = 0;
        if (!readValue(stream, jsonSize) || jsonSize > MAX_FLORA_JSON) { return false; }
        if (jsonSize > 0) {
            std::string json(jsonSize, '\0');
            stream.read(json.data(), jsonSize);
            if (!stream.good()) { return false; }
            TerrainFloraDto dto;
            Rain::JsonDecoder decoder;
            std::istringstream jsonStream(json);
            if (!decoder.decode(jsonStream, dto)) { return false; }
            flora = floraFromDto(dto);
        }
        FloraPoints trees;
        FloraPoints grassPoints;
        if (!readPoints(stream, trees) || !readPoints(stream, grassPoints)) { return false; }
        outData = std::move(data);
        outFlora = std::move(flora);
        outTrees = std::move(trees);
        outGrassPoints = std::move(grassPoints);
        return true;
    }

    void write(
        std::ostream &stream, const TerrainData &data, const FloraSettings &flora, const FloraPoints &trees,
        const FloraPoints &grassPoints
    ) {
        writeHeader(stream);
        writeValue(stream, data.cellsX);
        writeValue(stream, data.cellsZ);
        writeValue(stream, data.cellSize);
        writeValue(stream, data.layerShift);
        writeValue(stream, data.floraShift);
        stream.write(
            reinterpret_cast<const char *>(data.heights.data()),
            data.heights.size() * sizeof(uint16_t)
        );
        stream.write(reinterpret_cast<const char *>(data.layers.data()), data.layers.size());
        stream.write(
            reinterpret_cast<const char *>(data.floraMask.data()), data.floraMask.size()
        );
        // The vegetation settings go as a JSON blob (the Dto is already Rain-Codable — the binary
        // layout is not duplicated by hand).
        TerrainFloraDto dto = floraToDto(flora);
        std::ostringstream jsonStream;
        Rain::JsonEncoder encoder;
        encoder.encode(jsonStream, dto);
        const std::string json = jsonStream.str();
        writeValue(stream, static_cast<uint32_t>(json.size()));
        stream.write(json.data(), json.size());
        writePoints(stream, trees);
        writePoints(stream, grassPoints);
    }

    void encodeFloraReferences(const FloraSettings &flora, Rain::Encoder &references) {
        const TerrainFloraDto dto = floraToDto(flora);
        std::ostringstream unused;
        references.encode(unused, dto);
    }

} // namespace TerrainSerialization

} // namespace Panda
