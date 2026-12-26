// Engine smoke test. `--write-shader-includes <default-shaders/include>` — write
// the generated HLSL UBO blocks (ShaderInterface) and exit; otherwise — the tests: freshness
// of the generated includes in Resources, temporal stability of the occlusion volume (the CPU
// logic of the window) and cascaded sun shadows (CSM) end to end. A World with a plane,
// a cube above it and a sun at the side is rendered in the usual way (WorldView::render, without
// physics and scripts); the HDR frame of the view is read back, and the cube shadow on the plane
// is checked by pixels along the middle row (the camera looks straight down, screen +x = world +x
// — the row order on readback differs between backends, the columns are the same). Without
// shadows the same points are equally bright.

#include <Fern/Events/WindowEvents.hpp>
#include <Fern/Fern.hpp>
#include <Foundation/Foundation.hpp>
#include <Foundation/GraphicsAPI.hpp>
#include <Miren/Miren.hpp>
#include <Panda.hpp>
#include <Panda/Assets/Base/AssetHandler.hpp>
#include <Panda/Assets/StaticResources.hpp>
#include <Panda/GameLogic/GameContext.hpp>
#include <Panda/GameLogic/World.hpp>
#include <Panda/Assets/Base/AssetImporterBase.hpp>
#include <Panda/Assets/Base/CookedMesh.hpp>
#include <Panda/Renderer/OcclusionVolume.hpp>
#include <Panda/Renderer/RenderingSettings.hpp>
#include <Panda/Serialization/SettingsMapper.hpp>
#include <Panda/Runtime/AssetPack.hpp>
#include <Panda/Runtime/GameFiles.hpp>
#include <Panda/Runtime/RuntimeManifest.hpp>
#include <Panda/Renderer/WorldView.hpp>
#include <Panda/Renderer/ShaderInterface/ShaderInterface.hpp>
#include <Panda/Extensions/Extensions.hpp>
#include <Panda/Extensions/Settings.hpp>
#include <Panda/Serialization/ComponentDtos.hpp>
#include <Panda/Serialization/AssetsMapper.hpp>
#include <Panda/Serialization/ReferenceCollector.hpp>
#include <Panda/Serialization/WorldMapper.hpp>
#include <Panda/Assets/WorldAsset.hpp>
#include <Panda/Instances/InstanceComponent.hpp>
#include <Panda/Instances/Instances.hpp>
#include <Rain/Coders/BinaryDecoder.hpp>
#include <Rain/Coders/BinaryEncoder.hpp>
#include <Rain/Coders/JsonDecoder.hpp>
#include <Rain/Coders/JsonEncoder.hpp>
#include <Panda/Packages/PackageLoader.hpp>
#if PANDA_SMOKE_HAS_PHYSICS
#include <Panda/Physics/Physics3D.hpp>
#include <Panda/Physics/PhysicsExtensions.hpp>
#endif
#if PANDA_SMOKE_HAS_TERRAIN
#include <Panda/Terrain/FloraDistances.hpp>
#include <Panda/Terrain/TerrainAsset.hpp>
#include <Panda/Terrain/TerrainComponents.hpp>
#include <Panda/Terrain/TerrainExtensions.hpp>
#endif

#include <Rain/Value.hpp>
#include <PandaUI/Elements/Label.hpp>
#include <PandaUI/Elements/NumberField.hpp>
#include <PandaUI/Elements/Slider.hpp>
#include <PandaUI/Elements/Control.hpp>
#include <PandaUI/Elements/SafeAreaView.hpp>
#include <PandaUI/Elements/ScrollView.hpp>
#include <PandaUI/Elements/TextField.hpp>
#include <PandaUI/Runtime/Context.hpp>
#include <PandaUIFernMiren/Platform.hpp>

#include <fstream>
#include <memory>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/packing.hpp>

#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {

constexpr int TARGET_SIZE = 512;

// Perspective for the clip range of the backend: GL — [-1,1] (NO), Metal/D3D — [0,1] (ZO).
// The variant does not affect the screen geometry (w is the same, only z differs),
// but ZO does not lose the slab at the near plane to clipping and is twice as precise in depth.
glm::mat4 perspectiveForBackend(float fovyRadians, float aspect, float zNear, float zFar) {
    if (Foundation::ACTIVE_GRAPHICS_TRAITS.homogeneousDepth) {
        return glm::perspective(fovyRadians, aspect, zNear, zFar);
    }
    return glm::perspectiveZO(fovyRadians, aspect, zNear, zFar);
}

// The test has no file assets — only the builtin objects of StaticResources and runtime assets
// (the shadow atlas): the resolve returns what has already been created.
class SmokeAssetHandler final : public Panda::AssetHandler {
public:
    SmokeAssetHandler()
        : Panda::AssetHandler(Foundation::getAllocator()) {}

    // The worlds the checks place: the text of the file of each, by the id of its asset.
    std::unordered_map<Panda::AssetId, std::string> worlds;

    bool hasAsset(Panda::AssetId id) const override {
        return m_loadedAssets.contains(id) || worlds.contains(id);
    }
    void reload(Panda::AssetId id) {
        loadInternal(id, true);
    }

protected:
    Panda::Asset *loadInternal(Panda::AssetId id, bool forcedReload = false) override {
        auto it = m_loadedAssets.find(id);
        if (it != m_loadedAssets.end() && !forcedReload) { return it->second.asset; }
#ifdef PND_EDITOR
        const auto placed = worlds.find(id);
        if (placed != worlds.end()) {
            if (it != m_loadedAssets.end()) {
                F_DELETE(m_allocator, it->second.asset);
                m_loadedAssets.erase(it);
                bumpResolveGeneration();
            }
            // Read when its world is first asked for, as the editor reads a world file.
            auto *asset = F_NEW(m_allocator, Panda::WorldAsset)([id, text = placed->second](Panda::World &world) {
                Panda::Instances::loadTemplate(id, text, "World", world);
            });
            m_loadedAssets[id] = {asset};
            return asset;
        }
#endif
        return it != m_loadedAssets.end() ? it->second.asset : nullptr;
    }
};

// Brightness (R) of the pixel under a world point: projection through viewProj; the row order on
// readback follows the backend convention (GL — from the bottom, Metal/D3D — from the top).
float sampleWorld(const std::vector<uint8_t> &pixels, const glm::mat4 &viewProj, glm::vec3 worldPos) {
    const glm::vec4 clip = viewProj * glm::vec4(worldPos, 1.f);
    const glm::vec2 ndc = glm::vec2(clip) / clip.w;
    const float v = ndc.y * 0.5f + 0.5f;
    // Bilinear sampling at a subpixel position (pixel centers are at +0.5): the shadow edge
    // is measured more precisely than the pixel size.
    const float fx = (ndc.x * 0.5f + 0.5f) * TARGET_SIZE - 0.5f;
    const float fy = (Foundation::ACTIVE_GRAPHICS_TRAITS.originBottomLeft ? v : 1.f - v) * TARGET_SIZE - 0.5f;
    const int x0 = glm::clamp(static_cast<int>(std::floor(fx)), 0, TARGET_SIZE - 2);
    const int y0 = glm::clamp(static_cast<int>(std::floor(fy)), 0, TARGET_SIZE - 2);
    const float tx = glm::clamp(fx - static_cast<float>(x0), 0.f, 1.f);
    const float ty = glm::clamp(fy - static_cast<float>(y0), 0.f, 1.f);
    const auto at = [&](int x, int y) { return static_cast<float>(pixels[(y * TARGET_SIZE + x) * 4]); };
    const float top = glm::mix(at(x0, y0), at(x0 + 1, y0), tx);
    const float bottom = glm::mix(at(x0, y0 + 1), at(x0 + 1, y0 + 1), tx);
    return glm::mix(top, bottom, ty);
}

// World x coordinate of the shadow edge along the x axis (z = 0): the first crossing of the
// midpoint between dark and bright when scanning from x0 to x1 (linear interpolation between
// steps).
float shadowEdgeX(const std::vector<uint8_t> &pixels, const glm::mat4 &viewProj, float x0, float x1, float mid) {
    const float step = (x1 - x0) / 200.f;
    float previous = sampleWorld(pixels, viewProj, glm::vec3(x0, 0.f, 0.f));
    for (int i = 1; i <= 200; i++) {
        const float x = x0 + step * static_cast<float>(i);
        const float current = sampleWorld(pixels, viewProj, glm::vec3(x, 0.f, 0.f));
        if ((previous - mid) * (current - mid) <= 0.f && previous != current) {
            return x - step + step * (mid - previous) / (current - previous);
        }
        previous = current;
    }
    return x1;
}

// Average brightness (R, or another channel) of a block of pixels of the middle row around the
// world point (x, 0, 0).
float sampleGround(const std::vector<uint8_t> &pixels, const glm::mat4 &viewProj, float worldX, int channel = 0) {
    const glm::vec4 clip = viewProj * glm::vec4(worldX, 0.f, 0.f, 1.f);
    const float ndcX = clip.x / clip.w;
    const int column = static_cast<int>((ndcX * 0.5f + 0.5f) * TARGET_SIZE);
    float sum = 0.f;
    int count = 0;
    for (int y = TARGET_SIZE / 2 - 2; y <= TARGET_SIZE / 2 + 2; y++) {
        for (int x = column - 2; x <= column + 2; x++) {
            if (x < 0 || x >= TARGET_SIZE) { continue; }
            sum += pixels[(y * TARGET_SIZE + x) * 4 + channel];
            count++;
        }
    }
    return count > 0 ? sum / count : 0.f;
}

} // namespace

int main(int argc, const char **argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0); // output is visible even when redirected to a file
    if (argc == 3 && std::strcmp(argv[1], "--write-shader-includes") == 0) {
        std::string error;
        if (!Panda::ShaderInterface::writeIncludes(argv[2], error)) {
            std::printf("FAIL: %s\n", error.c_str());
            return 1;
        }
        std::printf("shader includes written to %s\n", argv[2]);
        return 0;
    }
    Fern::setUnattended(true); // nobody is at the machine: the window takes no keyboard and no input of it
    Fern::initialize();
    Fern::Window *window =
        Fern::createWindow("Panda Smoke: shadows", Fern::Rect(0, 0, 320, 320), Fern::WindowState::WindowStateNormal);
    Miren::initialize(window->getDrawingContext());
    auto *application = new Panda::Application(); // frame time for the material fields
    application->setMainWindow(window);

    auto *assetHandler = new SmokeAssetHandler();
    Panda::GameContext::setAssetHandler(assetHandler);
#if PANDA_SMOKE_HAS_PHYSICS
    Panda::GameContext::getPackageLoader().loadStatic(
        Panda::Physics::MODULE_ID, Panda::Physics::MODULE_VERSION, Panda::Physics::registerExtensions
    );
#endif
#if PANDA_SMOKE_HAS_TERRAIN
    Panda::GameContext::getPackageLoader().loadStatic(
        Panda::Terrain::MODULE_ID, Panda::Terrain::MODULE_VERSION, Panda::Terrain::registerExtensions
    );
#endif
    Panda::StaticResources::initStaticResources();

    // World: a 20×20 plane (white lit material), a 2 m cube above it, the sun from +x at 45°.
    auto *world = new Panda::World();
    Panda::Entity cubeEntity;
    {
        Panda::Entity ground = world->instantiateEntity();
        ground.setName("Ground");
        ground.getTransform().setScale({20.f, 1.f, 20.f});
        auto &groundMesh = ground.addComponent<Panda::RuntimeMeshComponent>();
        groundMesh.runtimeMesh = Panda::StaticResources::planeMesh.asBaseAsset();
        groundMesh.material = Panda::StaticResources::defaultLitMaterial.asBaseAsset();

        Panda::Entity cube = world->instantiateEntity();
        cubeEntity = cube;
        cube.setName("Cube");
        cube.getTransform().setPosition({0.f, 1.5f, 0.f});
        cube.getTransform().setScale({2.f, 2.f, 2.f});
        auto &cubeMesh = cube.addComponent<Panda::RuntimeMeshComponent>();
        cubeMesh.runtimeMesh = Panda::StaticResources::cubeMesh.asBaseAsset();
        cubeMesh.material = Panda::StaticResources::defaultLitMaterial.asBaseAsset();

        // Light: the component's forward = world -Z after the rotation; the direction TO the
        // light = -forward.
        Panda::Entity sun = world->instantiateEntity();
        sun.setName("Sun");
        const glm::vec3 toLight = glm::normalize(glm::vec3(1.f, 1.f, 0.f));
        sun.getTransform().setRotation(glm::quatLookAt(-toLight, glm::vec3(0.f, 1.f, 0.f)));
        auto &light = sun.addComponent<Panda::DirectionalLightComponent>();
        light.intensity = 1.f;
        // The sky lights the world: the light of its environment (it names no material: the
        // default sky, the studio picture) and a little flat ambient.
        Panda::Entity sky = world->instantiateEntity();
        sky.setName("Sky");
        sky.addComponent<Panda::SkyComponent>().ambientIntensity = 0.1f;
    }

    // The camera looks straight down from a height of 12 m: screen +x = world +x, the middle
    // row = z = 0.
    glm::vec3 cameraPosition(0.f, 12.f, 0.f);
    const glm::mat4 view = glm::lookAt(cameraPosition, glm::vec3(0.f), glm::vec3(0.f, 0.f, -1.f));
    const glm::mat4 projection = perspectiveForBackend(glm::radians(60.f), 1.f, 0.1f, 100.f);
    glm::mat4 viewProj = projection * view;
    glm::mat4 skyViewProj = viewProj;

    // The world is not simulated here: a frame of it is drawn through a view of its own, into
    // the targets of the view — the same HDR frame the game has.
    auto *worldView = new Panda::WorldView();
    worldView->resize(TARGET_SIZE, TARGET_SIZE);
    const auto drawWorld = [&] {
        Panda::ViewCamera camera;
        camera.viewProj = viewProj;
        camera.skyViewProj = skyViewProj;
        camera.position = cameraPosition;
        worldView->render(*world, camera);
    };
    // The readback of the frame that was just drawn: the scene color as it is (RGBA16F, linear
    // light). The checks compare the brightness a display without a curve would show — 8 bits,
    // clamped at 1.0.
    using RawFrame = std::vector<uint16_t>;
    const auto readScene = [&](RawFrame &raw) {
        raw.assign(TARGET_SIZE * TARGET_SIZE * 4, 0);
        return Miren::readTexture(worldView->postprocessingInputs(*world).color, raw.data());
    };
    const auto resolve = [](const RawFrame &raw, std::vector<uint8_t> &out) {
        for (size_t i = 0; i < raw.size(); i++) {
            out[i] = static_cast<uint8_t>(glm::clamp(glm::unpackHalf1x16(raw[i]), 0.f, 1.f) * 255.f + 0.5f);
        }
    };

    std::vector<uint8_t> pixels(TARGET_SIZE * TARGET_SIZE * 4);
    RawFrame rawPixels;
    auto renderAndRead = [&]() {
        for (int frame = 0; frame < 3; frame++) {
            drawWorld();
            Fern::pollEvents();
            Miren::frame();
        }
        const uint32_t ready = readScene(rawPixels);
        while (Miren::getFrameNumber() <= ready) {
            drawWorld();
            Fern::pollEvents();
            Miren::frame();
        }
        resolve(rawPixels, pixels);
    };

    int failures = 0;
    // The generated includes of the UBO blocks in Resources must match the C++ structures.
    std::printf("shader includes\n");
    {
        const std::string stale = Panda::ShaderInterface::checkIncludes(Panda::AssetImporterBase::getShaderIncludeRoot());
        std::printf("  [%s] generated includes match ShaderBlocks.hpp%s%s\n", stale.empty() ? " OK " : "FAIL",
                    stale.empty() ? "" : ": ", stale.c_str());
        if (!stale.empty()) { failures++; }
        // The field block of a built-in template in HLSL lists the fields of its material: the
        // block is bound as bytes, and a field missing on one side shifts every field after it
        // into its neighbor — a picture does not show that, the values stay plausible.
        const std::string shifted =
            Panda::StaticResources::checkTemplateFields(Panda::AssetImporterBase::getShaderIncludeRoot());
        std::printf("  [%s] field blocks match the template materials%s%s\n", shifted.empty() ? " OK " : "FAIL",
                    shifted.empty() ? "" : ": ", shifted.c_str());
        if (!shifted.empty()) { failures++; }
    }
    const auto report = [&](const char *name, bool ok) {
        std::printf("  [%s] %s\n", ok ? " OK " : "FAIL", name);
        if (!ok) { failures++; }
    };

    // The game has no shader reflection. The slots the renderer fills must survive the
    // cook in order, but a value from an editor frame must never travel with them.
    {
        using Type = Panda::MaterialFieldType;
        Panda::MaterialData material;
        material.inputs = {
            {"fade", Type::VEC4, Panda::Vec4(1.f, 2.f, 3.f, 4.f), true},
            {"map", Type::TEXTURE, Panda::StaticResources::transparentTexture.asBaseAsset(), true},
            {"strength", Type::FLOAT, 0.5f},
        };
        Panda::MaterialDataDto source, cooked, read;
        Panda::AssetsMapper::toFileDto(material, false, source);
        Panda::AssetsMapper::toDto(material, cooked);
        std::stringstream bytes;
        Rain::BinaryEncoder().encode(bytes, cooked);
        report(
            "runtime slots stay out of .mat and keep their places with empty values in the game",
            source.inputs.size() == 1 && source.inputs[0].name == "strength" &&
                Rain::BinaryDecoder().decode(bytes, read) && read.inputs.size() == 3 && read.inputs[0].name == "fade" &&
                std::get<Panda::Vec4>(read.inputs[0].value) == Panda::Vec4() && read.inputs[1].name == "map" &&
                std::get<Panda::AssetRef<Panda::Asset>>(read.inputs[1].value).getId() == 0 &&
                read.inputs[2].name == "strength" && std::get<float>(read.inputs[2].value) == 0.5f
        );
    }

    // An exception of the standard library reaches a `catch (const std::exception &)` of the
    // image: the image has no copy of the type info of std::exception of its own. A vendored
    // library built without RTTI that throws brings one, and where type info is compared by
    // address (Apple) such a catch is passed — the editor ended on a shader the conversion refused.
    std::printf("exceptions\n");
    {
        bool caught = false;
        try {
            static_cast<void>(std::stoi("not a number"));
        } catch (const std::exception &) {
            caught = true;
        } catch (...) {
            // It passed the catch above.
        }
        report("an exception of the standard library is caught as std::exception", caught);
    }

    // The pack of a game (AssetPack) and the files a loader opens through GameFiles: what was
    // written is what is read, an entry is found by its path, a path outside the pack is a file.
    std::printf("asset pack\n");
    {
        const std::filesystem::path folder = std::filesystem::temp_directory_path() / "panda-smoke-pack";
        std::error_code error;
        std::filesystem::remove_all(folder, error);
        std::filesystem::create_directories(folder, error);
        const std::filesystem::path loose = folder / "loose.txt";
        {
            std::ofstream file(loose, std::ios::binary);
            file << "a file on disk";
        }
        std::string binary(4099, '\0'); // not a multiple of the alignment, with zero bytes inside
        for (size_t i = 0; i < binary.size(); i++) { binary[i] = static_cast<char>(i * 7 + 3); }
        Panda::AssetPack::Writer writer;
        writer.add("Worlds/main.pworld", binary);
        writer.addFile("Texts/loose.txt", loose);
        writer.add("empty.bin", std::string());
        std::string writeError;
        const std::filesystem::path packFile = folder / Panda::AssetPack::FILE_NAME;
        report("pack is written", writer.write(packFile, writeError));

        auto pack = std::make_unique<Panda::AssetPack>();
        report("pack opens", pack->open(packFile) && pack->entries().size() == 3);
        const Panda::AssetPack::Entry *world = pack->find("Worlds/main.pworld");
        bool sameBytes = false;
        if (world != nullptr && world->size == binary.size() && world->offset % 16 == 0) {
            Foundation::Memory block = pack->read(*world);
            sameBytes = block.data != nullptr && std::memcmp(block.data, binary.data(), binary.size()) == 0;
            block.release();
        }
        report("an entry reads back byte for byte", sameBytes);
        report("an unknown path is not an entry", pack->find("Worlds/other.pworld") == nullptr);

        Panda::GameFiles::mount(folder, std::move(pack));
        size_t size = 0;
        Foundation::Memory text = Panda::GameFiles::read(folder / "Texts" / "loose.txt", size, true);
        report(
            "a file copied into the pack is read through GameFiles",
            text.data != nullptr && size == 14 && std::string(static_cast<const char *>(text.data)) == "a file on disk"
        );
        text.release();
        std::unique_ptr<std::istream> stream = Panda::GameFiles::open(folder / "Worlds" / "main.pworld");
        bool streamed = false;
        if (stream) {
            stream->seekg(0, std::ios::end);
            const std::streamoff length = stream->tellg();
            stream->seekg(4000, std::ios::beg);
            char tail[99];
            stream->read(tail, sizeof(tail));
            streamed = length == 4099 && stream->gcount() == 99 && std::memcmp(tail, binary.data() + 4000, 99) == 0;
        }
        report("an entry is a stream that seeks", streamed);
        report(
            "the pack answers for its folder, the disk for the rest",
            Panda::GameFiles::exists(folder / "empty.bin") && !Panda::GameFiles::exists(folder / "missing.bin") &&
                Panda::GameFiles::exists(loose) && !Panda::GameFiles::isPacked(loose)
        );
        Panda::GameFiles::unmount();
        report("unmounted: the entries are not files", !Panda::GameFiles::exists(folder / "empty.bin"));

        // A cooked model: the arrays come back as they went.
        std::vector<Panda::ImportedMeshData> meshes(2);
        meshes[0].primitives.resize(2);
        meshes[0].primitives[0].vertices.resize(5);
        meshes[0].primitives[0].vertices[3].pos = glm::vec3(1.f, 2.f, 3.f);
        meshes[0].primitives[0].vertices[3].uv = glm::vec2(0.25f, 0.75f);
        meshes[0].primitives[0].indices = {0, 1, 2, 2, 3, 4};
        meshes[1].primitives.resize(1);
        meshes[1].primitives[0].vertices.resize(3);
        meshes[1].primitives[0].indices = {2, 1, 0};
        std::stringstream cooked(std::ios::in | std::ios::out | std::ios::binary);
        Panda::CookedMesh::write(cooked, meshes);
        std::vector<Panda::ImportedMeshData> back;
        const bool read = Panda::CookedMesh::read(cooked, back);
        report(
            "a cooked mesh reads back",
            read && back.size() == 2 && back[0].primitives.size() == 2 && back[0].primitives[0].vertices.size() == 5 &&
                back[0].primitives[0].vertices[3].pos == glm::vec3(1.f, 2.f, 3.f) &&
                back[0].primitives[0].vertices[3].uv == glm::vec2(0.25f, 0.75f) &&
                back[0].primitives[0].indices == meshes[0].primitives[0].indices && back[0].primitives[1].vertices.empty() &&
                back[1].primitives[0].indices == meshes[1].primitives[0].indices
        );
        std::stringstream garbage("not a mesh at all, just some text that is long enough");
        report("a file that is not a cooked mesh is refused", !Panda::CookedMesh::read(garbage, back) && back.empty());
        std::filesystem::remove_all(folder, error);
    }

    // The mark of the content of a model file (MeshSettings::sourceHash) is what the editor
    // compares to tell whether the file says something new. The same text with the line endings
    // of another system is the same content — a checkout that changes them must not import
    // every model again — and the settings read from a file carry the mark of that file.
    std::printf("model content mark\n");
    {
        const std::filesystem::path folder = std::filesystem::temp_directory_path() / "panda-smoke-model";
        std::error_code error;
        std::filesystem::remove_all(folder, error);
        std::filesystem::create_directories(folder, error);
        const std::string text = "{\n  \"asset\": {\"version\": \"2.0\"},\n  \"materials\": [{\"name\": \"leaf\"}]\n}\n";
        std::string otherEndings;
        for (const char symbol : text) {
            if (symbol == '\n') { otherEndings += '\r'; }
            otherEndings += symbol;
        }
        std::string otherContent = text;
        otherContent.replace(otherContent.find("leaf"), 4, "bark");
        const auto write = [&](const char *name, const std::string &bytes) {
            std::ofstream(folder / name, std::ios::binary) << bytes;
            return folder / name;
        };
        const std::string mark = Panda::AssetImporterBase::gltfContentHash(write("model.gltf", text));
        report("a mark is sixteen hex digits", mark.size() == 16);
        report(
            "line endings do not change the mark",
            mark == Panda::AssetImporterBase::gltfContentHash(write("endings.gltf", otherEndings))
        );
        report(
            "another content has another mark",
            mark != Panda::AssetImporterBase::gltfContentHash(write("content.gltf", otherContent))
        );
        report("a missing file has no mark", Panda::AssetImporterBase::gltfContentHash(folder / "none.gltf").empty());
        Panda::AssetInfo::MeshSettings settings;
        const bool read = Panda::AssetImporterBase::loadGltfMeshMeta(folder / "model.gltf", folder, settings);
        report(
            "the settings of a model carry the mark of its file",
            read && settings.sourceHash == mark && settings.materials.size() == 1 && settings.materials[0].name == "leaf"
        );
        std::filesystem::remove_all(folder, error);
    }

    // Occlusion volume, temporal stability (context/lighting.md, "Temporal stability") — the CPU logic of the
    // window: chunks fade in with a ramp and do not go out while they lie within the falloff
    // radius from the focus; a rebake for the sun is a single channel transition with a smooth
    // cross-fade, and it does not touch the chunk weights.
    std::printf("occlusion volume stability\n");
    {
        Panda::OcclusionVolume volume;
        Panda::OcclusionVolume::Settings settings;
        settings.cellSize = 2.f;
        settings.windowChunks = 4;
        // A lattice of crowns 20 × 20 m over the whole field.
        const auto collect =
            [](const glm::vec3 &minWorld, const glm::vec3 &maxWorld, std::vector<Panda::Occluder> &out) {
                for (float x = std::floor(minWorld.x / 20.f) * 20.f; x <= maxWorld.x; x += 20.f) {
                    for (float z = std::floor(minWorld.z / 20.f) * 20.f; z <= maxWorld.z; z += 20.f) {
                        out.push_back({glm::vec3(x, 8.f, z), 4.f, 3.f, 0.8f});
                    }
                }
            };
        const auto floorMod = [](int value, int modulus) {
            const int result = value % modulus;
            return result < 0 ? result + modulus : result;
        };
        constexpr double DT = 1.0 / 60.0;
        const float maxStep = static_cast<float>(DT) / Panda::OcclusionVolume::FADE_SECONDS + 1.e-4f;
        glm::vec3 sun = glm::normalize(glm::vec3(1.f, 1.f, 0.f));
        glm::vec3 focus(0.f);
        std::array<float, Panda::OCCLUSION_MAX_CHUNKS> previousWeight{};
        std::array<glm::ivec2, Panda::OCCLUSION_MAX_CHUNKS> previousChunk{};
        float worstWeightStep = 0.f;
        bool weightDropped = false; // the weight dropped for a slot whose chunk did not change
        // The volume ramps run on the application clock: the frame is advanced by Application::tick
        // (it also polls the events and submits the Miren frame).
        const auto pump = [&]() {
            application->tick(DT);
            volume.update(settings, focus, sun, 1, collect);
            const Panda::OcclusionVolumeData &data = volume.data();
            for (size_t i = 0; i < data.chunks.size(); i++) {
                const float weight = data.chunks[i].weight;
                if (weight < previousWeight[i] - 1.e-6f && data.chunks[i].chunk == previousChunk[i]) {
                    weightDropped = true;
                }
                worstWeightStep = std::max(worstWeightStep, weight - previousWeight[i]);
                previousWeight[i] = weight;
                previousChunk[i] = data.chunks[i].chunk;
            }
            // A smoke test frame does not wait for vsync — the pause gives the background bakes
            // the time of a real frame (≥ 8 ms) while there are bakes to wait for, and a
            // millisecond otherwise. A fixed millisecond was an eighth of a frame: on a busy
            // machine a chunk was still baking when it had to be resident (one run in fifteen).
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            for (int waited = 1; waited < 8 && !volume.ready(); waited++) {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        };
        const auto settle = [&](int maxFrames) {
            for (int frame = 0; frame < maxFrames && !volume.ready(); frame++) { pump(); }
            return volume.ready();
        };
        report("window fills", settle(3000));
        for (int frame = 0; frame < 40; frame++) { pump(); } // the ramps reach 1
        report("chunk weights ramp continuously", worstWeightStep <= maxStep && !weightDropped);

        // Focus motion across chunk boundaries: in the settled state everything that lies before
        // the start of the falloff (fadeRadius − 16 cells) is resident with full weight — the
        // guarantee of the window placement plus a margin for the fade-in ramp of a chunk that
        // entered at the edge.
        const float chunkWorld = static_cast<float>(Panda::OcclusionVolume::CHUNK_CELLS) * settings.cellSize;
        bool residentInside = true;
        int settledFrames = 0;
        // 0.2 m per frame: the falloff band (16 cells) is 160 frames, a chunk at the edge has time
        // to bake and fade in (≈ 40 frames) before it enters the zone of full occlusion.
        for (int i = 0; i < 2000; i++) {
            focus.x += 0.2f;
            focus.z += 0.076f;
            pump();
            if (!volume.ready()) { continue; }
            settledFrames++;
            const Panda::OcclusionVolumeData &data = volume.data();
            const int window = static_cast<int>(data.windowChunks);
            const glm::vec2 focusXZ(focus.x, focus.z);
            const glm::ivec2 centerChunk(
                static_cast<int>(std::floor(focus.x / chunkWorld)), static_cast<int>(std::floor(focus.z / chunkWorld))
            );
            for (int cz = -3; cz <= 3; cz++) {
                for (int cx = -3; cx <= 3; cx++) {
                    const glm::ivec2 chunk = centerChunk + glm::ivec2(cx, cz);
                    const glm::vec2 boxMin = glm::vec2(chunk) * chunkWorld;
                    const glm::vec2 nearest = glm::clamp(focusXZ, boxMin, boxMin + chunkWorld);
                    if (glm::distance(nearest, focusXZ) >= data.fadeRadius - 16.f * data.cellSize) { continue; }
                    const Panda::OcclusionChunk &entry =
                        data.chunks[floorMod(chunk.y, window) * window + floorMod(chunk.x, window)];
                    if (entry.chunk != chunk || entry.weight < 0.999f) { residentInside = false; }
                }
            }
        }
        report("focus motion: chunks within fade radius stay resident", residentInside && settledFrames > 100);
        report("focus motion: no weight drops without chunk change", !weightDropped && worstWeightStep <= maxStep);

        // Sun rotation by 30° (> the 15° step): a sun pass — the weights do not change, the
        // cross-fade weight moves continuously and reaches the other channel.
        settle(3000);
        for (int frame = 0; frame < 40; frame++) { pump(); }
        const float blendBefore = volume.data().transmittanceBlend;
        const float blendTarget = blendBefore > 0.5f ? 0.f : 1.f;
        sun = glm::normalize(glm::vec3(std::cos(glm::radians(30.f)), 1.f, std::sin(glm::radians(30.f))));
        float previousBlend = blendBefore;
        float worstBlendStep = 0.f;
        bool blendReversed = false;
        bool weightsHeld = true;
        int frames = 0;
        for (; frames < 3000; frames++) {
            pump();
            const Panda::OcclusionVolumeData &data = volume.data();
            const float blend = data.transmittanceBlend;
            const float delta = (blend - previousBlend) * (blendTarget - blendBefore);
            if (delta < -1.e-6f) { blendReversed = true; }
            worstBlendStep = std::max(worstBlendStep, std::abs(blend - previousBlend));
            previousBlend = blend;
            for (uint32_t i = 0; i < data.windowChunks * data.windowChunks; i++) {
                if (data.chunks[i].weight < 0.999f) { weightsHeld = false; }
            }
            if (volume.ready() && std::abs(blend - blendTarget) < 1.e-6f) { break; }
        }
        report("sun pass: blend reaches the other channel", frames < 3000);
        report("sun pass: blend ramps continuously", worstBlendStep <= maxStep && !blendReversed);
        report("sun pass: chunk weights untouched", weightsHeld);
    }

    // World ↔ JSON through the mapper; the entities of the file by id — a compact JSON of each one
    // (a JSON value of Rain written out) for comparing the round trip independently of the
    // registry traversal order.
    const auto saveWorldJson = [](const Panda::World &world) {
        std::stringstream stream;
        Rain::JsonEncoder json(true);
        Panda::WorldMapper::save(world, json, stream);
        return stream.str();
    };
    const auto loadWorldJson = [](Panda::World &world, const std::string &text) {
        std::stringstream stream(text);
        Rain::JsonDecoder json;
        return Panda::WorldMapper::load(world, json, stream);
    };
    const auto entitiesJson = [&](const std::string &text) {
        std::map<uint32_t, std::string> result;
        Rain::Value document;
        Rain::parseJson(text, document);
        if (const Rain::Value *entities = document.find("entities")) {
            for (const Rain::Value &entity : entities->items()) { result[entity.find("id")->getUint()] = Rain::writeJson(entity); }
        }
        return result;
    };

    // What a number field reads (PandaUI::NumberField::evaluate): a number, or arithmetic of numbers
    // with the usual precedence and parentheses; a comma is a decimal point; a text that is not a
    // whole expression yet gives no value (the field keeps the one it had).
    std::printf("arithmetic in a number field\n");
    {
        const auto reads = [](const char *text, double expected) {
            double value = 0.0;
            return PandaUI::NumberField::evaluate(text, value) && std::abs(value - expected) < 1e-9;
        };
        const auto refuses = [](const char *text) {
            double value = 0.0;
            return !PandaUI::NumberField::evaluate(text, value);
        };
        report("a number is read as it is", reads("1.5", 1.5) && reads("-2", -2.0) && reads(".5", 0.5) && reads("2e3", 2000.0));
        report("multiplication goes before addition", reads("2+3*4", 14.0) && reads("10-4/2", 8.0));
        report("parentheses and signs", reads("(1 + 0.5) / 4", 0.375) && reads("-(2*3)", -6.0) && reads("2*-3", -6.0));
        report("a comma reads as a decimal point", reads("1,5", 1.5) && reads("0,25*4", 1.0));
        report("an expression that is not whole gives no value", refuses("2*") && refuses("(1+2") && refuses("-") && refuses("1/0") && refuses("abc"));
    }

    // The loop of an application at rest (Application::loop, setRestInterval) waits in
    // Fern::waitEvents until its time or an event of a window: with no event it lasts until its
    // time — it does not return at once (a core spinning) and does not hold on past it (a frame
    // that never comes). The system wakes a wait for its own reasons too (the loop waits again
    // then); a real event of a window ends the attempt — the mouse of someone at the machine over
    // the window of the check — and the next one is made. Only a quiet attempt is measured.
    std::printf("a wait for events\n");
    {
        Fern::EventQueue *queue = Fern::getEventQueue();
        bool measured = false;
        bool rested = false;
        double seconds = 0.0;
        int waits = 0; // a wait that does not wait is a loop of thousands of them
        for (int attempt = 0; attempt < 20 && !measured; attempt++) {
            Fern::pollEvents();
            queue->reset(); // what came before is not this check's
            const auto start = std::chrono::steady_clock::now();
            seconds = 0.0;
            waits = 0;
            while (!queue->hasEvents() && seconds < 0.05 && waits < 1000) {
                Fern::waitEvents(0.05 - seconds);
                waits++;
                seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
            }
            measured = !queue->hasEvents();
            rested = measured && seconds >= 0.05 && seconds < 1.0 && waits <= 25;
        }
        queue->reset();
        if (!measured) {
            std::printf("    events kept coming: no quiet moment to measure the rest in\n");
        } else if (!rested) {
            std::printf("    the rest lasted %.3f s in %d waits (0.05 s in a few)\n", seconds, waits);
        }
        report("a rest with no event lasts until its time, and not past it", rested || !measured);
    }

    // Nobody reads the events while the loop of the system holds the application: a menu is open, a
    // window is dragged by its edge. What came meanwhile — hundreds of mouse moves a second — waits in
    // the queue, however long it lasts, and is read in its order: the last one may be the request to
    // quit.
    std::printf("events nobody read for long\n");
    {
        Fern::EventQueue queue;
        const int moves = 200000;
        const auto mark = [](int i) { return static_cast<uint16_t>(i % 60000); }; // fits the width of a size event
        for (int i = 0; i < moves; i++) { queue.postSizeEvent(mark(i), 0, nullptr); }
        queue.postAppQuitRequest();
        int inOrder = 0;
        const Fern::Event *event = queue.poll();
        while (event != nullptr && event->type == Fern::EventType::WindowResize &&
               static_cast<const Fern::WindowResizeEvent *>(event)->getWidth() == mark(inOrder)) {
            inOrder++;
            event = queue.poll();
        }
        const bool quitIsLast =
            event != nullptr && event->type == Fern::EventType::QuitRequest && queue.poll() == nullptr;
        report("they wait in the queue, all of them in their order", inOrder == moves && quitIsLast);
    }

    // A font that needs no file, for the checks of the UI below: every character 8 wide, a line 20
    // high.
    const auto fixedFont = [] {
        PandaUI::FontAtlas::CpuAtlas cpu;
        cpu.rgbaPixels.assign(4, 255);
        cpu.width = cpu.height = 1;
        cpu.pixelSize = 16.f;
        cpu.ascent = 15.f;
        cpu.descent = -5.f;
        cpu.lineHeight = 20.f;
        cpu.valid = true;
        for (uint32_t c = 32; c < 127; c++) { cpu.glyphs[c].advanceX = 8.f; }
        return PandaUI::FontAtlas::createFromCpuAtlas(
            std::move(cpu),
            [](void *, const PandaUI::FontAtlas::AtlasData &) { return PandaUI::TextureHandle{1, PandaUI::Size(1.f, 1.f)}; },
            nullptr
        );
    };

    // A finger in a scroll view (PandaUI::Context, View::takesTouch), as on iOS: a drag that begins
    // on a button scrolls the list and the button lets go without its action; a tap is the button's;
    // an up-and-down drag on a row that goes sideways moves the list around it, a sideways one the
    // row; a slider keeps its finger; a finger coming down on a list still moving stops it and
    // presses nothing; a list let go goes on at the speed of the finger, however often its events
    // come, and one let go by a finger that stood still stays.
    std::printf("a finger in a scroll view\n");
    {
        using namespace PandaUI;
        Context context;
        auto root = std::make_shared<View>();
        root->layout().setSize(Size(300.f, 200.f));
        auto list = std::make_shared<ScrollView>();
        list->layout().setSize(Size(300.f, 200.f));
        list->setAutomaticallyAdjustsContentSize(true);
        auto column = std::make_shared<View>();
        column->layout().setFlexDirection(FlexDirection::Column);
        column->layout().setWidth(Length::points(300.f));
        list->addSubview(column);
        // The content, 460 high in a list 200 high: a row of five buttons that goes sideways
        // (y 0..60), a slider (60..100), six buttons (100..460).
        int rowPressed = -1, pressed = -1;
        auto row = std::make_shared<ScrollView>();
        row->setScrollDirection(ScrollDirection::Horizontal);
        row->layout().setSize(Size(300.f, 60.f));
        row->setAutomaticallyAdjustsContentSize(true);
        auto strip = std::make_shared<View>();
        strip->layout().setFlexDirection(FlexDirection::Row);
        row->addSubview(strip);
        for (int i = 0; i < 5; i++) {
            auto button = std::make_shared<Control>();
            button->layout().setSize(Size(120.f, 60.f));
            button->setPrimaryAction([&rowPressed, i](Control &) { rowPressed = i; });
            strip->addSubview(button);
        }
        column->addSubview(row);
        auto slider = std::make_shared<Slider>();
        slider->layout().setSize(Size(300.f, 40.f));
        column->addSubview(slider);
        for (int i = 0; i < 6; i++) {
            auto button = std::make_shared<Control>();
            button->layout().setSize(Size(300.f, 60.f));
            button->setPrimaryAction([&pressed, i](Control &) { pressed = i; });
            column->addSubview(button);
        }
        root->addSubview(list);
        context.setRootView(root);
        context.updateViewportSize(Size(300.f, 200.f));
        context.layoutIfNeeded();

        int finger = 0;
        double now = 0.0; // the moments of the events, as the host of a window gives them
        const auto drag = [&](Point from, Point to, int steps, double seconds = 0.1, double rest = 0.0) {
            PointerEvent event;
            event.type = PointerType::Touch;
            event.pointerId = ++finger;
            event.position = from;
            event.timestamp = now += 1.0;
            context.handlePointerDown(event);
            for (int step = 1; step <= steps; step++) {
                const float t = static_cast<float>(step) / static_cast<float>(steps);
                event.position = Point(from.x + (to.x - from.x) * t, from.y + (to.y - from.y) * t);
                event.timestamp = now += seconds / steps;
                context.handlePointerMove(event);
            }
            event.timestamp = now += rest;
            context.handlePointerUp(event);
        };
        // Back to the top, standing still: what a drag left of its fling is spent.
        const auto settle = [&] {
            for (int frame = 0; frame < 240; frame++) {
                list->update(1.0 / 60.0);
                row->update(1.0 / 60.0);
            }
            list->setContentOffset(Point(0.f, 0.f));
            row->setContentOffset(Point(0.f, 0.f));
            pressed = rowPressed = -1;
        };

        drag(Point(150.f, 150.f), Point(150.f, 70.f), 8); // up from the first button
        report("a drag from a button scrolls the list", list->getContentOffset().y > 40.f);
        report("the button lets go without its action", pressed == -1);
        settle();

        drag(Point(150.f, 150.f), Point(150.f, 150.f), 0);
        report("a tap is the button's", pressed == 0 && list->getContentOffset().y == 0.f);
        settle();

        drag(Point(150.f, 50.f), Point(150.f, 5.f), 6); // up on the row
        report("up and down on a row: the list around it moves",
               list->getContentOffset().y > 20.f && row->getContentOffset().x == 0.f && rowPressed == -1);
        settle();

        drag(Point(200.f, 30.f), Point(60.f, 30.f), 8); // sideways on the row
        report("sideways on the row: the row moves",
               row->getContentOffset().x > 60.f && list->getContentOffset().y == 0.f && rowPressed == -1);
        settle();

        drag(Point(30.f, 80.f), Point(200.f, -120.f), 8); // over the slider, more up than to the right
        report("a slider keeps its finger", slider->getValue() > 0.6f && list->getContentOffset().y == 0.f);
        settle();

        drag(Point(150.f, 190.f), Point(150.f, 110.f), 2); // a flick: the list goes on by itself
        const float flung = list->getContentOffset().y;
        drag(Point(150.f, 150.f), Point(150.f, 150.f), 0); // a finger on it while it moves
        const float caught = list->getContentOffset().y;
        for (int frame = 0; frame < 30; frame++) { list->update(1.0 / 60.0); }
        report("a finger on a moving list stops it and presses nothing",
               flung > 0.f && pressed == -1 && list->getContentOffset().y == caught);

        // How far the list goes by itself after 60 points in a fifth of a second.
        const auto thrown = [&](int steps, double rest) {
            settle();
            drag(Point(150.f, 190.f), Point(150.f, 130.f), steps, 0.2, rest);
            const float letGo = list->getContentOffset().y;
            for (int frame = 0; frame < 240; frame++) { list->update(1.0 / 60.0); }
            return list->getContentOffset().y - letGo;
        };
        // How far past its end a list thrown against it goes, drawn so many times a second.
        const auto bounced = [&](int frames) {
            settle();
            drag(Point(150.f, 190.f), Point(150.f, 70.f), 6);
            float past = 0.f;
            for (int frame = 0; frame < 2 * frames; frame++) {
                list->update(1.0 / frames);
                past = std::max(past, list->getBounds().origin.y - 260.f);
            }
            return past;
        };
        const float past60 = bounced(60), past120 = bounced(120);
        report(
            "a list thrown against its end bounces alike at any frame rate",
            past60 > 10.f && std::abs(past60 - past120) < past60 * 0.2f
        );
        const float at60 = thrown(12, 0.0), at120 = thrown(24, 0.0), rested = thrown(12, 0.3);
        report(
            "a list let go goes on at the speed of the finger, not of its events",
            at60 > 100.f && at60 < 200.f && std::abs(at60 - at120) < 3.f && rested == 0.f
        );
    }

    // A finger on text in a scroll view (PandaUI::TextField, Context::revealCaret). The finger says
    // what it is only after the down: a swipe is the list's and leaves the caret, the selection
    // and the focus as they were; a tap puts the caret, and a second one in its place takes the
    // word — the chain of clicks is one for a mouse and a finger (PointerEvent::clickCount); a
    // finger held still selects the word and goes on selecting, and the list does not take it. A
    // mouse selects from its press, as before. And the caret stays in sight: after typing,
    // deleting and moving it, and when the list gets lower over a caret that was in sight — not
    // over one the user scrolled away from.
    std::printf("a finger on text in a scroll view\n");
    {
        using namespace PandaUI;
        Context context;
        context.setFontAtlas(fixedFont());

        auto root = std::make_shared<View>();
        root->layout().setSize(Size(300.f, 200.f));
        auto list = std::make_shared<ScrollView>();
        list->layout().setSize(Size(300.f, 200.f));
        list->setBounces(false);
        // Forty lines "wordNN tail", 12 characters each with its end; a line every 23 points.
        const size_t lineLength = 12;
        std::string text;
        for (int i = 0; i < 40; i++) {
            char line[16];
            std::snprintf(line, sizeof(line), "word%02d tail", i);
            if (i > 0) { text += '\n'; }
            text += line;
        }
        auto field = std::make_shared<TextField>(text);
        field->setNumberOfLines(0);
        field->setFont(Font(16.f));
        field->setLineSpacing(3.f);
        field->setContentInsets(EdgeInsets(4.f, 8.f, 4.f, 8.f));
        field->layout().setWidth(Length::points(300.f));
        field->layout().setFlexShrink(0.f);
        list->addSubview(field);
        root->addSubview(list);
        context.setRootView(root);
        context.updateViewportSize(Size(300.f, 200.f));
        context.update(0.0);

        // The point of a character in the window, as the list stands now.
        const auto at = [&](int line, int column) {
            return Point(8.f + 8.f * static_cast<float>(column),
                         4.f + 23.f * static_cast<float>(line) + 10.f - list->getContentOffset().y);
        };
        const auto index = [&](int line, int column) { return static_cast<size_t>(line) * lineLength + static_cast<size_t>(column); };
        const auto caretInSight = [&] {
            const Rect caret = field->convertRectToView(field->caretRect(), list.get());
            const Rect shown = list->getBounds();
            return caret.minY() >= shown.minY() - 0.5f && caret.maxY() <= shown.maxY() + 0.5f;
        };
        const auto frames = [&](int count) {
            for (int frame = 0; frame < count; frame++) { context.update(1.0 / 60.0); }
        };
        int finger = 0;
        PointerEvent touch;
        touch.type = PointerType::Touch;
        const auto down = [&](Point position) {
            touch.pointerId = ++finger;
            touch.position = position;
            context.handlePointerDown(touch);
        };
        const auto move = [&](Point to, int steps) {
            const Point from = touch.position;
            for (int step = 1; step <= steps; step++) {
                const float t = static_cast<float>(step) / static_cast<float>(steps);
                touch.position = Point(from.x + (to.x - from.x) * t, from.y + (to.y - from.y) * t);
                context.handlePointerMove(touch);
            }
        };
        const auto up = [&] { context.handlePointerUp(touch); };
        const auto key = [&](Key code, bool command) {
            KeyEvent event;
            event.key = code;
            event.isSuperDown = command;
            context.handleKeyDown(event);
        };
        const auto type = [&](uint32_t codepoint) {
            TextInputEvent event;
            event.codepoint = codepoint;
            context.handleTextInput(event);
        };

        const size_t caretAtStart = field->getSelectionEnd();
        down(Point(150.f, 150.f));
        move(Point(150.f, 70.f), 8);
        up();
        report("a swipe over text scrolls the list", list->getContentOffset().y > 40.f);
        report("the swipe leaves the caret, the selection and the focus as they were",
               field->getSelectionEnd() == caretAtStart && !field->hasSelection() && context.getFocusedView() == nullptr);
        frames(240); // what the swipe left of its fling is spent
        list->setContentOffset(Point(0.f, 0.f));

        down(at(2, 3));
        up();
        report("a tap puts the caret and gives the focus",
               context.getFocusedView() == field.get() && !field->hasSelection() && field->getSelectionEnd() == index(2, 3));
        down(at(2, 3));
        up();
        report("a second tap in its place takes the word",
               field->getSelectionStart() == index(2, 0) && field->getSelectionEnd() == index(2, 6));
        frames(30); // the chain of taps is over

        down(at(1, 2));
        frames(40); // held still for two thirds of a second
        const bool wordTaken = field->getSelectionStart() == index(1, 0) && field->getSelectionEnd() == index(1, 6);
        move(at(5, 9), 8); // down the text, further than a swipe
        const bool listStood = list->getContentOffset().y == 0.f;
        up();
        report("a finger held still selects the word under it", wordTaken);
        report("and goes on selecting: the list does not take it",
               listStood && field->getSelectionStart() == index(1, 0) && field->getSelectionEnd() == index(5, 11));
        report("a finger hovers nothing: there is no mouse", context.getHoveredView() == nullptr);

        PointerEvent mouse;
        mouse.type = PointerType::Mouse;
        mouse.button = PointerButton::Left;
        frames(60); // not the second click of the tap before
        mouse.position = at(0, 0);
        context.handlePointerDown(mouse);
        mouse.position = at(0, 4);
        context.handlePointerMove(mouse);
        context.handlePointerUp(mouse);
        report("a mouse selects from its press, as before",
               field->getSelectionStart() == index(0, 0) && field->getSelectionEnd() == index(0, 4) &&
                   list->getContentOffset().y == 0.f);

        key(Key::Down, true); // to the end of the text, 700 points below the list
        frames(1);
        report("a caret moved out of sight is scrolled to", list->getContentOffset().y > 600.f && caretInSight());
        const float atEnd = list->getContentOffset().y;
        for (int i = 0; i < 4; i++) { type('\n'); }
        frames(1);
        report("typing new lines keeps the caret in sight", list->getContentOffset().y > atEnd + 60.f && caretInSight());
        const float afterTyping = list->getContentOffset().y;
        for (int i = 0; i < 4; i++) { key(Key::Backspace, false); }
        frames(1);
        report("deleting them too", list->getContentOffset().y < afterTyping && caretInSight());
        key(Key::Up, true);
        frames(1);
        report("and back at the start of the text", list->getContentOffset().y == 0.f && caretInSight());

        down(at(7, 3)); // the last line but one in sight
        up();
        frames(1);
        const bool stood = list->getContentOffset().y == 0.f;
        root->layout().setSize(Size(300.f, 100.f)); // a keyboard came up: half the height is left
        list->layout().setSize(Size(300.f, 100.f));
        frames(1);
        report("a list that got lower keeps the caret in sight",
               stood && list->getContentOffset().y > 0.f && caretInSight() && field->getSelectionEnd() == index(7, 3));
        list->setContentOffset(Point(0.f, 500.f)); // the user went to read further down
        root->layout().setSize(Size(300.f, 200.f));
        list->layout().setSize(Size(300.f, 200.f));
        frames(1);
        report("a caret the user scrolled away from is left there", list->getContentOffset().y == 500.f);
    }

    // A no-break space in a text (PandaUI::FontAtlas, TextLayout, Label, TextField): the narrow
    // one a system puts into the time and the date it formats — 10:41 AM, 2026 г. A face that has
    // the character gives it its own advance, a face without it its own space, and neither draws
    // anything in its place: not the '?' of a character nobody has. A line does not end at it.
    // What measures a text and what draws it agree on it: a label draws the text after the space
    // where it measured it, the caret of a field stands there, and a double click takes the word
    // beside it. On the bundled faces: Inter has the character, JetBrains Mono has not.
    std::printf("a no-break space in a text\n");
    {
        using namespace PandaUI;
        const auto face = [](const char *path) {
            Panda::FileData data = Panda::AssetImporterBase::loadBinaryData(path);
            std::shared_ptr<FontAtlas> atlas = FontAtlas::createFromMemory(
                data.memory.data,
                data.size,
                32.f,
                [](void *, const FontAtlas::AtlasData &) { return TextureHandle{1, Size(1.f, 1.f)}; },
                nullptr
            );
            data.memory.release();
            return atlas;
        };
        const std::shared_ptr<FontAtlas> sans = face("default-fonts/Inter/InterDisplay-Regular.ttf");
        const std::shared_ptr<FontAtlas> mono = face("default-fonts/JetBrainsMono/JetBrainsMono-Regular.ttf");
        if (!sans || !mono) {
            report("the bundled faces are read", false);
        } else {
            constexpr uint32_t narrow = 0x202F;
            const std::string space = "\xE2\x80\xAF"; // U+202F
            const std::string time = "10:41" + space + "AM";
            const float size = 16.f;
            const auto same = [](float value, float expected) { return std::abs(value - expected) < 0.01f; };

            // The entry of the face itself, with nothing to draw.
            const auto own = [](const std::shared_ptr<FontAtlas> &font) {
                const FontAtlas::GlyphRef ref = font->resolveGlyph(narrow);
                return ref.atlas == font.get() && ref.glyph && ref.glyph->x1 <= ref.glyph->x0;
            };
            const float sansNarrow = sans->advance(narrow, size), sansSpace = sans->advance(' ', size);
            const float monoNarrow = mono->advance(narrow, size), monoSpace = mono->advance(' ', size);
            const bool asTheFaceHasIt = own(sans) && sansNarrow > 0.f && sansNarrow < sansSpace;
            const bool asItsSpace = own(mono) && monoSpace > 0.f && monoNarrow == monoSpace;
            if (!asTheFaceHasIt || !asItsSpace) {
                std::printf(
                    "    Inter: %.3f of a space %.3f, its own %d; JetBrains Mono: %.3f of a space %.3f, its own %d\n",
                    sansNarrow,
                    sansSpace,
                    own(sans) ? 1 : 0,
                    monoNarrow,
                    monoSpace,
                    own(mono) ? 1 : 0
                );
            }
            report(
                "a face gives the narrow no-break space its own advance, a face without one its space",
                asTheFaceHasIt && asItsSpace
            );

            // "year 2026 г." and "today 10:41 AM" in a width that takes the text up to its no-break
            // space and not what stands after it: the date and the time go to the next line whole.
            const auto secondLine = [&](const std::string &head, const std::string &tail) {
                TextLayoutOptions options;
                options.fontSize = size;
                options.numberOfLines = 0;
                options.maxWidth = sans->measureText(head, size).width + 0.5f;
                const TextLayoutResult lines = TextLayout::layout(*sans, head + tail, options);
                return lines.lines.size() == 2 ? lines.lines[1].start : std::string::npos;
            };
            const size_t dateLine = secondLine("year 2026" + space, "\xD0\xB3.");
            const size_t timeLine = secondLine("today 10:41" + space, "AM");
            if (dateLine != 5 || timeLine != 6) {
                std::printf(
                    "    the second line starts at byte %d of the date (5) and at %d of the time (6)\n",
                    static_cast<int>(dateLine),
                    static_cast<int>(timeLine)
                );
            }
            report("a line does not end at a no-break space", dateLine == 5 && timeLine == 6);

            const Color red(1.f, 0.f, 0.f, 1.f), green(0.f, 1.f, 0.f, 1.f), blue(0.f, 0.f, 1.f, 1.f);
            Context context;
            context.setFontAtlas(sans);
            context.setFontAtlas(mono, FontWeight::Regular, FontFamily::Mono);
            auto root = std::make_shared<View>();
            root->layout().setFlexDirection(FlexDirection::Column);
            root->layout().setAlignItems(Align::Start);
            const auto label = [&](FontFamily family, const Color &color) {
                auto view = std::make_shared<Label>(time);
                view->setFont(Font(size, FontWeight::Regular, family));
                view->setTextColor(color);
                root->addSubview(view);
                return view;
            };
            auto sansLabel = label(FontFamily::Sans, red);
            auto monoLabel = label(FontFamily::Mono, green);
            auto field = std::make_shared<TextField>(time);
            TextFieldAppearance appearance = field->appearance();
            appearance.text = blue;
            field->setAppearance(appearance);
            field->layout().setWidth(Length::points(200.f));
            root->addSubview(field);
            context.setRootView(root);
            context.updateViewportSize(Size(300.f, 200.f));
            context.update(0.0);

            // The left edges of the glyphs drawn in a color, in the order of the text.
            const auto glyphsIn = [&](const Color &color) {
                std::vector<float> lefts;
                int corner = 0;
                for (const DrawVertex &vertex : context.getDrawList().vertices) {
                    if (std::abs(vertex.color.r - color.r) > 0.01f || std::abs(vertex.color.g - color.g) > 0.01f ||
                        std::abs(vertex.color.b - color.b) > 0.01f) {
                        continue;
                    }
                    if (corner++ % 4 == 0) { lefts.push_back(vertex.position.x); }
                }
                return lefts;
            };
            // Where a face draws a glyph from its pen.
            const auto bearing = [&](const FontAtlas &font, uint32_t codepoint) {
                return font.resolveGlyph(codepoint).glyph->x0 * (size / font.getPixelSize());
            };
            // Seven glyphs, none for the space, and the M as far from the 1 as the label measured.
            const auto drawnAsMeasured = [&](const Label &view, const FontAtlas &font, const Color &color) {
                const std::vector<float> lefts = glyphsIn(color);
                const float measured = view.intrinsicContentSize().width - font.advance('M', size) +
                                       bearing(font, 'M') - bearing(font, '1');
                const bool ok = lefts.size() == 7 && same(lefts[6] - lefts[0], measured);
                if (!ok) {
                    std::printf(
                        "    %d glyphs drawn (7), the last %.2f from the first (%.2f measured)\n",
                        static_cast<int>(lefts.size()),
                        lefts.empty() ? 0.f : lefts.back() - lefts.front(),
                        measured
                    );
                }
                return ok;
            };
            const bool sansDrawn = drawnAsMeasured(*sansLabel, *sans, red);
            const bool monoDrawn = drawnAsMeasured(*monoLabel, *mono, green);
            report("a label draws nothing for it, and the text after it where it measured it", sansDrawn && monoDrawn);

            // The caret from the end of the field: two steps back it stands before the A, where the
            // A is drawn; one more takes it over the space as over one character.
            context.setFocusedView(field.get());
            const auto step = [&] {
                KeyEvent event;
                event.key = Key::Left;
                context.handleKeyDown(event);
                context.update(0.0);
            };
            // The glyphs are where they are drawn in the window; the caret is there too.
            const auto caretDrawn = [&] { return field->convertRectToView(field->caretRect(), nullptr); };
            step();
            step();
            const std::vector<float> lefts = glyphsIn(blue);
            const float beforeA = caretDrawn().origin.x;
            const size_t indexBeforeA = field->getSelectionEnd();
            step();
            const float beforeSpace = caretDrawn().origin.x;
            const bool caret = lefts.size() == 7 && indexBeforeA == 8 &&
                               same(beforeA, lefts[5] - bearing(*sans, 'A')) && field->getSelectionEnd() == 5 &&
                               same(beforeA - beforeSpace, sansNarrow);
            if (!caret) {
                std::printf(
                    "    the caret at byte %d (8): %.2f, the A: %.2f; a step back to byte %d (5): %.2f (%.2f)\n",
                    static_cast<int>(indexBeforeA),
                    beforeA,
                    lefts.size() == 7 ? lefts[5] - bearing(*sans, 'A') : 0.f,
                    static_cast<int>(field->getSelectionEnd()),
                    beforeA - beforeSpace,
                    sansNarrow
                );
            }
            report("the caret of a field stands where the text after it is drawn", caret);

            PointerEvent mouse;
            mouse.type = PointerType::Mouse;
            mouse.button = PointerButton::Left;
            // On the M.
            mouse.position = Point(lefts.size() == 7 ? lefts[6] + 2.f : 0.f, caretDrawn().origin.y + 4.f);
            for (int click = 0; click < 2; click++) {
                context.handlePointerDown(mouse);
                context.handlePointerUp(mouse);
            }
            if (field->getSelectionStart() != 8 || field->getSelectionEnd() != 10) {
                std::printf(
                    "    bytes %d to %d are taken (8 to 10)\n",
                    static_cast<int>(field->getSelectionStart()),
                    static_cast<int>(field->getSelectionEnd())
                );
            }
            report(
                "a double click takes the word beside it",
                field->getSelectionStart() == 8 && field->getSelectionEnd() == 10
            );
        }
    }

    // Which press in a row it is (PointerEvent::clickCount) is told by the moments of the presses,
    // not by the frames they came in: a frame that took long breaks no double click, and two slow
    // clicks that waited for its end are not one.
    std::printf("clicks in a row\n");
    {
        using namespace PandaUI;
        struct Probe final : View {
            int clickCount = 0;
            bool pointerDown(PointerEvent &event) override {
                clickCount = event.clickCount;
                return true;
            }
        };
        Context context;
        auto root = std::make_shared<Probe>();
        context.setRootView(root);
        context.updateViewportSize(Size(100.f, 100.f));
        context.update(0.0);
        const auto clickAt = [&](double timestamp) {
            PointerEvent mouse;
            mouse.type = PointerType::Mouse;
            mouse.button = PointerButton::Left;
            mouse.position = Point(50.f, 50.f);
            mouse.timestamp = timestamp;
            context.handlePointerDown(mouse);
            context.handlePointerUp(mouse);
            return root->clickCount;
        };
        clickAt(10.0);
        context.update(0.5);
        const int soon = clickAt(10.2);
        clickAt(20.0);
        const int late = clickAt(21.0);
        if (soon != 2 || late != 1) {
            std::printf("    0.2 s apart over a frame of 0.5 s: %d (2); 1 s apart in one frame: %d (1)\n", soon, late);
        }
        report("the clicks of a chain are counted by the moments of the presses", soon == 2 && late == 1);
    }

    // What a press reaches (PandaUI::Context, View::setEnabled, View::contextMenu). A disabled view
    // is still what the pointer is over — its tooltip shows, and nothing behind it is pressed —
    // and the press it does not take goes on to the views above it. The menu of a view is asked
    // for by the secondary button and by a finger held still: the finger then presses nothing,
    // and where no view has a menu the button is a press like any other.
    std::printf("what a press reaches\n");
    {
        using namespace PandaUI;
        // Counts the presses that reach it, and the requests for its menu when it has one.
        struct Probe final : View {
            bool hasMenu = false;
            int presses = 0, menus = 0;
            bool pointerDown(PointerEvent &) override {
                presses++;
                return true;
            }
            bool contextMenu(PointerEvent &) override {
                if (hasMenu) { menus++; }
                return hasMenu;
            }
        };
        Context context;
        context.setFontAtlas(fixedFont()); // a tooltip is a text
        auto root = std::make_shared<View>();
        const auto place = [](View &view, float x) {
            view.layout().setPositionType(PositionType::Absolute);
            view.layout().setPosition(Edge::Left, Length::points(x));
            view.layout().setPosition(Edge::Top, Length::points(0.f));
            view.layout().setSize(Size(100.f, 100.f));
        };
        int behindPressed = 0, frontPressed = 0, innerPressed = 0, menuPressed = 0;
        const auto button = [](int &pressed) {
            auto control = std::make_shared<Control>();
            control->setPrimaryAction([&pressed](Control &) { pressed++; });
            return control;
        };
        // A disabled button over an enabled one (x 0..100); a disabled button in a row that takes
        // presses (100..200); a button in a view with a menu (200..300).
        auto behind = button(behindPressed);
        auto front = button(frontPressed);
        front->setEnabled(false);
        front->setTooltip("Off");
        place(*behind, 0.f);
        place(*front, 0.f);
        root->addSubview(behind);
        root->addSubview(front);
        auto row = std::make_shared<Probe>();
        auto inner = button(innerPressed);
        inner->setEnabled(false);
        place(*row, 100.f);
        place(*inner, 0.f);
        row->addSubview(inner);
        root->addSubview(row);
        auto menu = std::make_shared<Probe>();
        menu->hasMenu = true;
        auto inMenu = button(menuPressed);
        place(*menu, 200.f);
        place(*inMenu, 0.f);
        menu->addSubview(inMenu);
        root->addSubview(menu);
        context.setRootView(root);
        context.updateViewportSize(Size(300.f, 200.f));
        context.update(0.0);
        const auto frames = [&](int count) {
            for (int frame = 0; frame < count; frame++) { context.update(1.0 / 60.0); }
        };
        PointerEvent mouse;
        mouse.type = PointerType::Mouse;
        mouse.button = PointerButton::Left;
        const auto click = [&](Point position) {
            mouse.position = position;
            context.handlePointerDown(mouse);
            context.handlePointerUp(mouse);
        };

        mouse.position = Point(50.f, 50.f);
        context.handlePointerMove(mouse);
        const bool over = context.getHoveredView() == front.get() && context.viewAt(mouse.position) == front.get();
        frames(40); // two thirds of a second over it
        const bool tooltip = context.subviews().size() == 2;
        click(Point(50.f, 50.f));
        report("a disabled view is what the pointer is over: its tooltip shows, a click on it is nobody's",
               over && tooltip && frontPressed == 0 && behindPressed == 0);
        click(Point(150.f, 50.f));
        report("a press it does not take goes on to the views above it", row->presses == 1 && innerPressed == 0);

        PointerEvent touch;
        touch.type = PointerType::Touch;
        touch.pointerId = 1;
        touch.position = Point(250.f, 50.f);
        context.handlePointerDown(touch);
        frames(40); // held still for two thirds of a second
        context.handlePointerUp(touch);
        report("a finger held still asks for the menu of what is under it and presses nothing",
               menu->menus == 1 && menu->presses == 0 && menuPressed == 0);
        frames(60);
        mouse.button = PointerButton::Right;
        click(Point(250.f, 50.f));
        const bool asked = menu->menus == 2 && menu->presses == 0 && menuPressed == 0;
        click(Point(150.f, 50.f)); // the row has no menu
        report("the secondary button asks for the menu, and is a press where there is none", asked && row->presses == 2);
    }

    // The safe area of a window (Context::setSafeAreaInsets, PandaUI::SafeAreaView): no desktop
    // has one. What keeps to it follows it when it changes — a device that turns — and a view
    // that joins the window later, an overlay too, takes what the window has by then.
    std::printf("the safe area of a window\n");
    {
        using namespace PandaUI;
        Context context;
        auto root = std::make_shared<View>();
        const auto filled = [](SafeAreaView &safe) {
            auto content = std::make_shared<View>();
            content->layout().setFlexGrow(1.f);
            safe.addSubview(content);
            return content;
        };
        auto safe = std::make_shared<SafeAreaView>();
        auto content = filled(*safe);
        root->addSubview(safe);
        context.setRootView(root);
        context.updateViewportSize(Size(300.f, 200.f));
        context.update(0.0);
        const bool whole = content->getWorldFrame().origin.y == 0.f && content->getWorldFrame().size.height == 200.f;
        context.setSafeAreaInsets(EdgeInsets(40.f, 0.f, 20.f, 0.f)); // the top and the bottom
        context.update(0.0);
        const bool follows = content->getWorldFrame().origin.y == 40.f && content->getWorldFrame().size.height == 140.f;
        auto sheet = std::make_shared<SafeAreaView>();
        auto sheetContent = filled(*sheet);
        context.addOverlay(sheet);
        context.update(0.0);
        const bool joined = sheetContent->getWorldFrame().origin.y == 40.f && sheetContent->getWorldFrame().size.height == 140.f;
        context.setSafeAreaInsets(EdgeInsets(10.f, 0.f, 0.f, 0.f));
        context.update(0.0);
        const bool both = content->getWorldFrame().origin.y == 10.f && sheetContent->getWorldFrame().origin.y == 10.f;
        report("a safe area view keeps to the insets of its window: as they change, and one that joins later",
               whole && follows && joined && both);
    }

    // A UI at rest (PandaUI::FernMiren::Platform over PandaUI::Context): a host may say the size,
    // the scale and the safe area of its window every frame, and what the context has already
    // costs nothing — no layout pass and no new draw list. Nothing on the screen shows a UI that
    // lays the same thing out again every frame.
    std::printf("a UI at rest\n");
    {
        using namespace PandaUI;
        Context context;
        auto root = std::make_shared<View>();
        auto box = std::make_shared<View>();
        box->layout().setSize(Size(40.f, 40.f));
        root->addSubview(box);
        context.setRootView(root);
        FernMiren::Platform platform;
        platform.init(window, context);
        const bool first = context.update(0.0); // the first frame is laid out and drawn
        const uint64_t laidOut = context.layoutPassCount();
        int drawn = 0;
        for (int frame = 0; frame < 60; frame++) {
            platform.syncViewport();
            if (context.update(1.0 / 60.0)) { drawn++; }
        }
        const uint64_t passes = context.layoutPassCount() - laidOut;
        if (passes != 0 || drawn != 0) {
            std::printf(
                "    60 frames of a window that did not change: %llu layout passes, %d draw lists\n",
                static_cast<unsigned long long>(passes),
                drawn
            );
        }
        report(
            "a window that has not changed costs its UI no layout and no draw list",
            first && laidOut > 0 && passes == 0 && drawn == 0
        );
    }

    // An animated change (PandaUI::animate, PandaUI::Animation). The change is made at once — the
    // layout, and with it the input, has the views where they go — and only what is drawn is on
    // its way; a change made while another is on its way goes on from what is drawn; what left
    // is drawn until its transition ends and then nothing of it is kept; with the animations off
    // the same code shows its result at once. A picture shows one frame of this, and the frames
    // of the views are not what the user sees.
    std::printf("an animated change\n");
    {
        using namespace PandaUI;
        // What the UI draws in a color: the top of it and how much of its height its clip leaves.
        struct Drawn {
            bool any = false;
            float top = 0.f;
            float height = 0.f;
        };
        const auto drawnIn = [](const Context &context, const Color &color) {
            const DrawList &list = context.getDrawList();
            Drawn drawn;
            float top = 0.f, bottom = 0.f;
            for (const DrawCommand &command : list.commands) {
                for (uint32_t index = 0; index < command.indexCount; index++) {
                    const DrawVertex &vertex = list.vertices[list.indices[command.indexOffset + index]];
                    if (std::abs(vertex.color.r - color.r) > 0.01f || std::abs(vertex.color.g - color.g) > 0.01f ||
                        std::abs(vertex.color.b - color.b) > 0.01f) {
                        continue;
                    }
                    float y = vertex.position.y;
                    if (command.hasClip) {
                        y = std::clamp(
                            y, command.clipRect.origin.y, command.clipRect.origin.y + command.clipRect.size.height
                        );
                    }
                    top = drawn.any ? std::min(top, y) : y;
                    bottom = drawn.any ? std::max(bottom, y) : y;
                    drawn.any = true;
                }
            }
            drawn.top = top;
            drawn.height = bottom - top;
            return drawn;
        };
        const auto near = [](float value, float expected) { return std::abs(value - expected) < 1.5f; };

        const Color red(1.f, 0.f, 0.f, 1.f), green(0.f, 1.f, 0.f, 1.f), blue(0.f, 0.f, 1.f, 1.f);
        Context context;
        auto root = std::make_shared<View>();
        root->layout().setFlexDirection(FlexDirection::Column);
        const auto box = [&root](const Color &color) {
            auto view = std::make_shared<View>();
            view->layout().setSize(Size(100.f, 40.f));
            view->setBackgroundColor(color);
            root->addSubview(view);
            return view;
        };
        auto first = box(red);
        auto middle = box(green);
        auto last = box(blue);
        context.setRootView(root);
        context.updateViewportSize(Size(200.f, 200.f));
        context.update(0.0);
        const Animation second = Animation::linear(1.f);

        // The middle box closes: the last one is under the first at once, and is drawn on its way
        // there; what the middle one looked like is covered as it comes.
        animate(second, [&] { middle->setCollapsed(true); });
        const bool there = last->getFrame().origin.y == 40.f && context.isAnimating();
        context.update(0.0); // the frame the change starts from
        const Drawn from = drawnIn(context, blue);
        context.update(0.5);
        const Drawn halfway = drawnIn(context, blue);
        const Drawn closing = drawnIn(context, green);
        if (!there || !near(from.top, 80.f) || !near(halfway.top, 60.f) || !closing.any ||
            !near(closing.height, 20.f)) {
            std::printf(
                "    the frame of the last box at %.1f; drawn at %.1f, then at %.1f; the closing one %.1f high\n",
                last->getFrame().origin.y,
                from.top,
                halfway.top,
                closing.any ? closing.height : -1.f
            );
        }
        report(
            "an animated change is made at once and drawn on its way",
            there && near(from.top, 80.f) && near(halfway.top, 60.f) && closing.any && near(closing.height, 20.f)
        );

        // Opened again halfway: both go on from where they are drawn, and arrive.
        animate(second, [&] { middle->setCollapsed(false); });
        context.update(0.0);
        const Drawn turned = drawnIn(context, blue);
        const Drawn opening = drawnIn(context, green);
        context.update(2.0);
        const Drawn back = drawnIn(context, blue);
        const Drawn open = drawnIn(context, green);
        const bool goesOn = near(turned.top, 60.f) && opening.any && near(opening.height, 20.f);
        const bool arrives = near(back.top, 80.f) && near(open.height, 40.f) && !context.isAnimating();
        if (!goesOn || !arrives) {
            std::printf(
                "    turned back: the last box drawn at %.1f, the middle one %.1f high; at the end at %.1f and %.1f "
                "high\n",
                turned.top,
                opening.any ? opening.height : -1.f,
                back.top,
                open.height
            );
        }
        report("a change turned back on its way goes on from what is drawn", goesOn && arrives);

        // Removed and destroyed: what it looked like is drawn to the end of its transition, and
        // then nothing is left of it.
        animate(second, [&] { root->removeSubview(middle); });
        const std::weak_ptr<View> removed = middle;
        middle.reset();
        context.update(0.0);
        context.update(0.5);
        const Drawn leaving = drawnIn(context, green);
        context.update(0.6);
        const Drawn left = drawnIn(context, green);
        const bool gone =
            removed.expired() && leaving.any && near(leaving.height, 20.f) && !left.any && !context.isAnimating();
        if (!gone) {
            std::printf(
                "    the removed view %s; halfway %.1f high, at the end %s, the context %s\n",
                removed.expired() ? "is destroyed" : "is kept",
                leaving.any ? leaving.height : -1.f,
                left.any ? "still drawn" : "not drawn",
                context.isAnimating() ? "still animates" : "is at rest"
            );
        }
        report("a removed view is drawn until its transition ends, and nothing of it is kept", gone);

        // The content of a scroll view goes to its new offset the same way: a mark at 100 of a
        // content of 220, in a view 60 high at 80 of the window.
        const Color yellow(1.f, 1.f, 0.f, 1.f);
        auto list = std::make_shared<ScrollView>();
        list->layout().setSize(Size(100.f, 60.f));
        for (const float height : {100.f, 20.f, 100.f}) {
            auto part = std::make_shared<View>();
            part->layout().setHeight(height);
            if (height == 20.f) { part->setBackgroundColor(yellow); }
            list->addSubview(part);
        }
        root->addSubview(list);
        context.update(0.0);
        list->setContentOffset(Point(0.f, 80.f));
        animate(second, [&] { list->setContentOffset(Point(0.f, 100.f)); });
        const bool scrolledAtOnce = list->getBounds().origin.y == 100.f;
        context.update(0.0);
        const Drawn before = drawnIn(context, yellow);
        context.update(0.5);
        const Drawn along = drawnIn(context, yellow);
        context.update(1.0);
        const Drawn after = drawnIn(context, yellow);
        const bool scrolls = scrolledAtOnce && near(before.top, 100.f) && near(along.top, 90.f) &&
                             near(after.top, 80.f) && !context.isAnimating();
        if (!scrolls) {
            std::printf(
                "    a mark of the content drawn at %.1f, then at %.1f, at the end at %.1f\n",
                before.top,
                along.top,
                after.top
            );
        }
        report("the content of a scroll view is drawn on its way to an offset", scrolls);
        root->removeSubview(list);

        // With the animations off the same code shows its result at once.
        setAnimationsEnabled(false);
        animate(second, [&] { first->setCollapsed(true); });
        const bool rests = !context.isAnimating();
        context.update(0.0);
        const bool atOnce = rests && near(drawnIn(context, blue).top, 0.f) && !drawnIn(context, red).any;
        setAnimationsEnabled(true);
        report("with the animations off a change is shown at once", atOnce);
    }

    // What comes after an animated change (the completion of PandaUI::animate) is called once and
    // only when nothing of the change is on its way: not before animate returns, not while a run
    // of it goes, not while somebody who kept its Transaction has work of it left — a tree that
    // makes its rows a frame later. With the animations off it is called by the next update; when
    // the window it waited for is destroyed first, never. Inside withoutAnimation a change is
    // made at once, in an animated one too.
    std::printf("what comes after an animated change\n");
    {
        using namespace PandaUI;
        const Color red(1.f, 0.f, 0.f, 1.f), blue(0.f, 0.f, 1.f, 1.f);
        // The top of what the UI draws in a color (the boxes here are not clipped).
        const auto topOf = [](const Context &context, const Color &color) {
            const DrawList &list = context.getDrawList();
            float top = -1.f;
            for (const DrawVertex &vertex : list.vertices) {
                if (std::abs(vertex.color.r - color.r) > 0.01f || std::abs(vertex.color.b - color.b) > 0.01f) {
                    continue;
                }
                top = top < 0.f ? vertex.position.y : std::min(top, vertex.position.y);
            }
            return top;
        };
        const auto near = [](float value, float expected) { return std::abs(value - expected) < 1.5f; };
        Context context;
        auto root = std::make_shared<View>();
        root->layout().setFlexDirection(FlexDirection::Column);
        const auto box = [&root](const Color &color) {
            auto view = std::make_shared<View>();
            view->layout().setSize(Size(100.f, 40.f));
            view->setBackgroundColor(color);
            root->addSubview(view);
            return view;
        };
        auto top = box(red);
        auto bottom = box(blue);
        context.setRootView(root);
        context.updateViewportSize(Size(200.f, 300.f));
        context.update(0.0);
        const Animation second = Animation::linear(1.f);

        int finished = 0;
        Transaction kept;
        animate(
            second,
            [&] {
                top->setOffset(Point(0.f, 100.f));
                withoutAnimation([&] { bottom->setOffset(Point(0.f, 100.f)); });
                kept = Transaction::current();
            },
            [&] { finished++; }
        );
        const bool notBefore = finished == 0;
        context.update(0.0);
        const float still = topOf(context, red), moved = topOf(context, blue);
        context.update(0.5);
        const float halfway = topOf(context, red);
        const bool onItsWay = finished == 0;
        context.update(0.6);
        context.update(0.0);
        // Its runs are over; who kept it has work of it left, made by the same animation.
        const bool held = finished == 0 && near(topOf(context, red), 100.f);
        kept.perform([&] { top->setOffset(Point()); });
        kept = Transaction();
        context.update(0.0);
        context.update(0.5);
        const float back = topOf(context, red);
        const bool goesOn = finished == 0;
        context.update(0.6);
        context.update(0.0);
        const bool once = finished == 1;
        context.update(1.0);
        const bool called =
            notBefore && onItsWay && held && goesOn && once && finished == 1 && near(halfway, 50.f) && near(back, 50.f);
        if (!called || !near(still, 0.f) || !near(moved, 140.f)) {
            std::printf(
                "    called %d time(s): %s animate returned, %s on its way, %s kept, %s the work of the keeper; "
                "drawn at %.1f halfway and %.1f on the way back; "
                "the change made without animation drawn at %.1f next to %.1f\n",
                finished,
                notBefore ? "after" : "before",
                onItsWay ? "not" : "already",
                held ? "not while" : "though",
                goesOn ? "after" : "before",
                halfway,
                back,
                moved,
                still
            );
        }
        report("what comes after is called once, when nothing of the change is on its way", called);
        report("inside withoutAnimation a change is made at once", near(still, 0.f) && near(moved, 140.f));

        setAnimationsEnabled(false);
        int after = 0;
        animate(second, [&] { top->setOffset(Point(0.f, 10.f)); }, [&] { after++; });
        const bool waits = after == 0 && context.isAnimating();
        context.update(0.0);
        const bool atRest = after == 1 && !context.isAnimating() && near(topOf(context, red), 10.f);
        setAnimationsEnabled(true);
        report("with the animations off it is called by the next update", waits && atRest);

        // A window destroyed with a view on its way, or with the task that kept the Transaction:
        // what waited for it would find nothing of the window, and is not called.
        int onItsWayThere = 0, keptThere = 0;
        {
            Context window;
            auto content = std::make_shared<View>();
            window.setRootView(content);
            window.updateViewportSize(Size(100.f, 100.f));
            window.update(0.0);
            animate(second, [&] { content->setOffset(Point(0.f, 50.f)); }, [&] { onItsWayThere++; });
            window.update(0.0);
            animate(second, [&] { window.postDeferred([kept = Transaction::current()] {}); }, [&] { keptThere++; });
        }
        context.update(0.0);
        context.update(2.0);
        if (onItsWayThere != 0 || keptThere != 0) {
            std::printf(
                "    called %d time(s) for a view on its way, %d time(s) for a kept transaction\n",
                onItsWayThere,
                keptThere
            );
        }
        report("what waited for a window that is destroyed is not called", onItsWayThere == 0 && keptThere == 0);
    }

    // The coordinates of a view (View::getBounds) are its own: what is asked in them — the place of
    // a press, the way of a drag, a rectangle — is what it would be with no transform, with no
    // scroll and at any place in the window. A view with a scale and a rotation is pressed where it
    // is drawn; the coordinates of a scroll view are those of its content.
    std::printf("the coordinates of a view\n");
    {
        using namespace PandaUI;
        struct Probe final : View {
            int presses = 0;
            Point pressedAt, dragged;
            bool pointerDown(PointerEvent &event) override {
                presses++;
                pressedAt = event.locationInView(this);
                return true;
            }
            bool pointerMove(PointerEvent &event) override {
                const Point from = event.previousLocationInView(this);
                const Point to = event.locationInView(this);
                dragged = Point(to.x - from.x, to.y - from.y);
                return true;
            }
        };
        const auto near = [](Point value, float x, float y) {
            return std::abs(value.x - x) < 0.01f && std::abs(value.y - y) < 0.01f;
        };
        const auto nearRect = [&](Rect value, Rect expected) {
            return near(value.origin, expected.origin.x, expected.origin.y) &&
                   std::abs(value.size.width - expected.size.width) < 0.01f &&
                   std::abs(value.size.height - expected.size.height) < 0.01f;
        };
        Context context;
        auto root = std::make_shared<View>();
        auto probe = std::make_shared<Probe>();
        probe->layout().setPositionType(PositionType::Absolute);
        probe->layout().setPosition(Edge::Left, Length::points(100.f));
        probe->layout().setPosition(Edge::Top, Length::points(50.f));
        probe->layout().setSize(Size(100.f, 100.f));
        root->addSubview(probe);
        context.setRootView(root);
        context.updateViewportSize(Size(300.f, 200.f));
        context.update(0.0);
        PointerEvent mouse;
        mouse.type = PointerType::Mouse;
        mouse.button = PointerButton::Left;

        // Twice as large and turned a quarter clockwise about its center (150, 100): it covers
        // 50..250 by 0..200. A press at (230, 40) is outside its frame and on its point (20, 10).
        probe->setScale(2.f);
        probe->setRotation(90.f);
        mouse.position = Point(230.f, 40.f);
        context.handlePointerDown(mouse);
        mouse.position = Point(250.f, 40.f);
        mouse.delta = Point(20.f, 0.f);
        context.handlePointerMove(mouse);
        context.handlePointerUp(mouse);
        const bool large =
            probe->presses == 1 && near(probe->pressedAt, 20.f, 10.f) && near(probe->dragged, 0.f, -10.f);
        if (!large) {
            std::printf(
                "    %d press(es) at (%.1f, %.1f), dragged by (%.1f, %.1f)\n",
                probe->presses,
                probe->pressedAt.x,
                probe->pressedAt.y,
                probe->dragged.x,
                probe->dragged.y
            );
        }
        // Half its size: it covers 125..175 by 75..125, and its frame around that is not it.
        probe->setRotation(0.f);
        probe->setScale(0.5f);
        mouse.delta = Point();
        mouse.position = Point(105.f, 55.f);
        context.handlePointerDown(mouse);
        context.handlePointerUp(mouse);
        const bool missed = probe->presses == 1;
        mouse.position = Point(130.f, 80.f);
        context.handlePointerDown(mouse);
        context.handlePointerUp(mouse);
        const bool small = missed && probe->presses == 2 && near(probe->pressedAt, 10.f, 10.f);
        report("a view with a transform is pressed where it is drawn, in its own coordinates", large && small);

        // The same turned view: a point and a rectangle of it to the window and back, and to the
        // view it is in, which is the whole window here.
        probe->setScale(2.f);
        probe->setRotation(90.f);
        const bool turned =
            near(probe->convertPointToView(Point(20.f, 10.f), nullptr), 230.f, 40.f) &&
            near(probe->convertPointFromView(Point(230.f, 40.f), nullptr), 20.f, 10.f) &&
            near(root->convertPointToView(Point(230.f, 40.f), probe.get()), 20.f, 10.f) &&
            nearRect(probe->convertRectToView(Rect(0.f, 0.f, 50.f, 25.f), root.get()), Rect(200.f, 0.f, 50.f, 100.f)) &&
            nearRect(probe->getWorldFrame(), Rect(50.f, 0.f, 200.f, 200.f));
        report("points and rectangles of a turned view convert there and back", turned);

        // A list 100 high at (0, 20) of the window, scrolled by 300, with a row at 340 of its
        // content and a probe in the row.
        auto list = std::make_shared<ScrollView>();
        list->layout().setPositionType(PositionType::Absolute);
        list->layout().setPosition(Edge::Left, Length::points(0.f));
        list->layout().setPosition(Edge::Top, Length::points(20.f));
        list->layout().setSize(Size(60.f, 100.f));
        for (int i = 0; i < 20; i++) {
            auto row = std::make_shared<View>();
            row->layout().setHeight(Length::points(40.f));
            row->layout().setFlexShrink(0.f);
            list->addSubview(row);
        }
        root->addSubview(list);
        context.update(0.0);
        list->setContentOffset(Point(0.f, 300.f));
        auto inRow = std::make_shared<Probe>();
        inRow->layout().setMargin(Edge::Left, 10.f);
        inRow->layout().setMargin(Edge::Top, 5.f);
        inRow->layout().setSize(Size(20.f, 20.f));
        list->getSubviews()[8]->addSubview(inRow);
        context.update(0.0);
        const Rect own = inRow->getBounds();
        mouse.position = Point(12.f, 50.f);
        context.handlePointerDown(mouse);
        context.handlePointerUp(mouse);
        const bool scrolled = nearRect(list->getBounds(), Rect(0.f, 300.f, 60.f, 100.f)) &&
                              nearRect(inRow->convertRectToView(own, list.get()), Rect(10.f, 325.f, 20.f, 20.f)) &&
                              nearRect(inRow->getWorldFrame(), Rect(10.f, 45.f, 20.f, 20.f)) &&
                              near(list->convertPointFromView(Point(12.f, 50.f), nullptr), 12.f, 330.f) &&
                              inRow->presses == 1 && near(inRow->pressedAt, 2.f, 5.f);
        if (!scrolled) {
            const Rect content = inRow->convertRectToView(own, list.get());
            const Rect window = inRow->getWorldFrame();
            std::printf(
                "    in the content at (%.1f, %.1f), in the window at (%.1f, %.1f); %d press(es) at (%.1f, %.1f)\n",
                content.origin.x,
                content.origin.y,
                window.origin.x,
                window.origin.y,
                inRow->presses,
                inRow->pressedAt.x,
                inRow->pressedAt.y
            );
        }
        report("the coordinates of a scroll view are those of its content", scrolled);
    }

    // What the layout of a view is given, it gives back — no scene reads a layout, the code of a
    // game does (`view.layout.width` of a script) —, the edge set last is the one in force, and a
    // value that is there already costs no pass.
    std::printf("the layout of a view\n");
    {
        using namespace PandaUI;
        auto view = std::make_shared<View>();
        Layout &layout = view->layout();
        bool same = true;
        const auto holds = [&](const char *what, auto set, auto get, auto... values) {
            const auto one = [&](auto value) {
                (layout.*set)(value);
                if ((layout.*get)() == value) { return; }
                std::printf("    %s gives back another value\n", what);
                same = false;
            };
            (one(values), ...);
        };
        const auto holdsLength = [&](const char *what, auto set, auto get) {
            holds(what, set, get, Length::points(12.f), Length::percent(50.f), Length::autoValue(), Length(7.f));
        };
        using A = Align;
        using D = FlexDirection;
        using J = Justify;
        using P = PositionType;
        holds("display", &Layout::setDisplay, &Layout::getDisplay, Display::None, Display::Flex);
        holds("positionType", &Layout::setPositionType, &Layout::getPositionType, P::Absolute, P::Relative);
        holds("alignSelf", &Layout::setAlignSelf, &Layout::getAlignSelf, A::Start, A::Center, A::End, A::Stretch);
        holds("alignSelf", &Layout::setAlignSelf, &Layout::getAlignSelf, A::Auto);
        holds("alignItems", &Layout::setAlignItems, &Layout::getAlignItems, A::Start, A::Center, A::End, A::Stretch);
        holds("alignContent", &Layout::setAlignContent, &Layout::getAlignContent, A::Center, A::End, A::Stretch);
        holds("alignContent", &Layout::setAlignContent, &Layout::getAlignContent, A::Start);
        holds("justifyContent", &Layout::setJustifyContent, &Layout::getJustifyContent, J::Center, J::End, J::Start);
        holds("justifyContent", &Layout::setJustifyContent, &Layout::getJustifyContent, J::SpaceBetween);
        holds("justifyContent", &Layout::setJustifyContent, &Layout::getJustifyContent, J::SpaceAround);
        holds("justifyContent", &Layout::setJustifyContent, &Layout::getJustifyContent, J::SpaceEvenly);
        holds("flexDirection", &Layout::setFlexDirection, &Layout::getFlexDirection, D::Row, D::Column);
        holds("flexWrap", &Layout::setFlexWrap, &Layout::getFlexWrap, Wrap::Wrap, Wrap::WrapReverse, Wrap::NoWrap);
        holds("flexGrow", &Layout::setFlexGrow, &Layout::getFlexGrow, 1.f, 0.f);
        holds("flexShrink", &Layout::setFlexShrink, &Layout::getFlexShrink, 1.f, 0.f);
        holds("gap", &Layout::setGap, &Layout::getGap, 6.f, 0.f);
        holds("rowGap", &Layout::setRowGap, &Layout::getRowGap, 3.f, 0.f);
        holdsLength("flexBasis", &Layout::setFlexBasis, &Layout::getFlexBasis);
        holdsLength("width", &Layout::setWidth, &Layout::getWidth);
        holdsLength("height", &Layout::setHeight, &Layout::getHeight);
        holdsLength("minWidth", &Layout::setMinWidth, &Layout::getMinWidth);
        holdsLength("minHeight", &Layout::setMinHeight, &Layout::getMinHeight);
        holdsLength("maxWidth", &Layout::setMaxWidth, &Layout::getMaxWidth);
        holdsLength("maxHeight", &Layout::setMaxHeight, &Layout::getMaxHeight);
        report("a layout gives back what it was given", same);

        layout.setPadding(4.f);
        layout.setPadding(Edge::Left, 1.f);
        const bool one = layout.getPadding() == EdgeInsets(4.f, 1.f, 4.f, 4.f);
        layout.setPadding(Edge::Horizontal, 2.f);
        const bool two = layout.getPadding() == EdgeInsets(4.f, 2.f, 4.f, 2.f);
        layout.setMargin(EdgeInsets(1.f, 2.f, 3.f, 4.f));
        const bool four = layout.getMargin() == EdgeInsets(1.f, 2.f, 3.f, 4.f);
        layout.setPosition(Edge::All, Length::percent(5.f));
        layout.setPosition(Edge::Top, 8.f);
        const bool placed = layout.getPosition(Edge::Top) == Length::points(8.f) &&
                            layout.getPosition(Edge::Bottom) == Length::percent(5.f);
        report("the edge set last is the one in force", one && two && four && placed);

        Context context;
        auto root = std::make_shared<View>();
        root->addSubview(view);
        context.setRootView(root);
        context.updateViewportSize(Size(100.f, 100.f));
        context.update(0.0);
        const uint64_t before = context.layoutPassCount();
        layout.setPadding(layout.getPadding());
        layout.setMargin(layout.getMargin());
        layout.setWidth(layout.getWidth());
        layout.setMaxHeight(layout.getMaxHeight());
        layout.setAlignItems(layout.getAlignItems());
        layout.setGap(layout.getGap());
        context.update(0.0);
        const bool free = context.layoutPassCount() == before;
        layout.setWidth(layout.getWidth().value + 1.f);
        context.update(0.0);
        report("a value the layout has already costs no pass", free && context.layoutPassCount() == before + 1);
    }

    // The size a view says by itself (PandaUI::View::intrinsicContentSize) and the frames it gives
    // its subviews by hand (View::layoutSubviews): a control of a project does both, and what is
    // in it is laid out in what they come to — in the same update, or it is a frame behind.
    std::printf("the size a view says and the frames it gives\n");
    {
        using namespace PandaUI;
        // Larger than what is in it by 20 and 10, as a button with room around its title.
        struct Roomy : View {
            Size intrinsicContentSize() const override {
                const Size needed = View::intrinsicContentSize();
                return Size(needed.width + 20.f, needed.height + 10.f);
            }
        };
        // Gives what is in it the left half of its own width.
        struct Halves : View {
            void layoutSubviews() override {
                if (half) { half->setFrame(Rect(0.f, 0.f, getBounds().size.width * 0.5f, 20.f)); }
            }
            std::shared_ptr<View> half;
        };
        const auto is = [](const View &view, float x, float y, float width, float height) {
            const Rect frame = view.getFrame();
            return frame.origin.x == x && frame.origin.y == y && frame.size.width == width &&
                   frame.size.height == height;
        };
        auto root = std::make_shared<View>();
        root->layout().setAlignItems(Align::Start);
        auto roomy = std::make_shared<Roomy>();
        roomy->layout().setAlignItems(Align::Center);
        roomy->layout().setJustifyContent(Justify::Center);
        auto title = std::make_shared<View>();
        title->layout().setSize(Size(40.f, 30.f));
        roomy->addSubview(title);
        root->addSubview(roomy);
        const Size asked = roomy->sizeThatFits(Size()); // in no window and before any layout
        Context context;
        context.setRootView(root);
        context.updateViewportSize(Size(200.f, 100.f));
        context.update(0.0);
        const bool first = is(*roomy, 0.f, 0.f, 60.f, 40.f) && is(*title, 10.f, 5.f, 40.f, 30.f);
        title->layout().setWidth(50.f);
        context.update(0.0);
        const bool follows = is(*roomy, 0.f, 0.f, 70.f, 40.f) && is(*title, 10.f, 5.f, 50.f, 30.f);
        roomy->layout().setWidth(100.f); // said by someone else
        context.update(0.0);
        const bool gives = is(*roomy, 0.f, 0.f, 100.f, 40.f) && is(*title, 25.f, 5.f, 50.f, 30.f);
        report(
            "a view with subviews says its own size, and they are laid out in it",
            asked.width == 60.f && asked.height == 40.f && first && follows && gives
        );

        auto outer = std::make_shared<Halves>(), inner = std::make_shared<Halves>();
        outer->layout().setAlignSelf(Align::Stretch);
        outer->half = inner;
        outer->addSubview(inner);
        inner->half = std::make_shared<View>();
        inner->addSubview(inner->half);
        auto filling = std::make_shared<View>();
        filling->layout().setFlexGrow(1.f);
        inner->half->addSubview(filling);
        root->addSubview(outer);
        context.update(0.0);
        const bool placed = is(*inner, 0.f, 0.f, 100.f, 20.f) && is(*filling, 0.f, 0.f, 50.f, 20.f);
        context.updateViewportSize(Size(400.f, 100.f));
        context.update(0.0);
        report(
            "what a view places by hand is there, with all that is in it, in the same update",
            placed && is(*inner, 0.f, 0.f, 200.f, 20.f) && is(*filling, 0.f, 0.f, 100.f, 20.f)
        );
    }

    // Static tag (an empty entt component): an entity duplicate, a world copy (Play) and .world
    // carry it over; removing it takes it away.
    std::printf("static tag\n");
    {
        Panda::Entity tagged = world->instantiateEntity();
        tagged.setName("Static");
        tagged.addTag<Panda::IsStaticComponent>();
        report("tag added", tagged.hasComponent<Panda::IsStaticComponent>());
        Panda::Entity clone = world->duplicateEntity(tagged);
        report("duplicate keeps the tag", clone.hasComponent<Panda::IsStaticComponent>());
        auto *copy = new Panda::World();
        *copy = *world;
        report("world copy keeps the tag", copy->getById(tagged.getId()).hasComponent<Panda::IsStaticComponent>());
        delete copy;
        // In the file the tag is a bool on the entity (in old worlds it is false for each one).
        const std::string json = saveWorldJson(*world);
        const std::map<uint32_t, std::string> entities = entitiesJson(json);
        const auto isStaticIn = [&](uint32_t id) {
            const auto it = entities.find(id);
            return it != entities.end() && it->second.find("\"isStatic\":true") != std::string::npos;
        };
        report("world file carries isStatic", isStaticIn(tagged.getId()) && !isStaticIn(cubeEntity.getId()));
        auto *restored = new Panda::World();
        report(
            "world restored from file keeps the tag",
            loadWorldJson(*restored, json) &&
                restored->getById(tagged.getId()).hasComponent<Panda::IsStaticComponent>() &&
                !restored->getById(cubeEntity.getId()).hasComponent<Panda::IsStaticComponent>()
        );
        delete restored;
        tagged.removeComponent<Panda::IsStaticComponent>();
        report("tag removed", !tagged.hasComponent<Panda::IsStaticComponent>());
        world->destroy(clone);
        world->destroy(tagged);
    }

    // A list field of a script (a std::vector in the class): an array in the world file, the
    // same list back from the file and from the binary world of a game, and every id of it seen
    // by the reference collector. The last one is what lets the cook of a game find the assets
    // and the worlds a script chooses among, with no list kept by hand (context/export.md).
    std::printf("script list fields\n");
    {
        const auto field = [](const char *name, Panda::ScriptFieldType type, Panda::ScriptFieldValue value) {
            Panda::ScriptFieldDto dto;
            dto.name = name;
            dto.fieldId = 7;
            dto.type = type;
            dto.value = std::move(value);
            return dto;
        };
        const std::vector<Panda::ScriptFieldDto> fields = {
            field("levels", Panda::ScriptFieldType::WORLD, std::vector<Panda::UUID>{Panda::UUID(101), Panda::UUID(102)}),
            field("delays", Panda::ScriptFieldType::FLOAT, std::vector<float>{0.5f, 1.5f}),
            field("counts", Panda::ScriptFieldType::INTEGER, std::vector<int32_t>{}),
            field("speed", Panda::ScriptFieldType::FLOAT, 2.f),
            field("texture", Panda::ScriptFieldType::TEXTURE, Panda::UUID(103)),
            field("clip", Panda::ScriptFieldType::ASSET, Panda::UUID(104)),
            field("music", Panda::ScriptFieldType::ASSET, std::vector<Panda::UUID>{Panda::UUID(105), Panda::UUID(106)}),
        };
        const Panda::ScriptListComponentDto written = {{}, {Panda::ExternalScriptDto("Menu", fields)}};
        const auto same = [&fields](const Panda::ScriptListComponentDto &read) {
            if (read.scripts.size() != 1 || read.scripts[0].scriptFields.size() != fields.size()) { return false; }
            for (size_t i = 0; i < fields.size(); i++) {
                const Panda::ScriptFieldDto &back = read.scripts[0].scriptFields[i];
                if (back.name != fields[i].name || back.type != fields[i].type) { return false; }
                if (Panda::isScriptFieldList(back.value) != Panda::isScriptFieldList(fields[i].value)) { return false; }
                const Panda::ScriptFieldItems a = Panda::scriptFieldItems(back.value);
                const Panda::ScriptFieldItems b = Panda::scriptFieldItems(fields[i].value);
                if (a.count != b.count || std::memcmp(a.data, b.data, a.count * sizeof(uint32_t)) != 0) { return false; }
            }
            return true;
        };

        std::stringstream text;
        Rain::JsonEncoder jsonEncoder(true);
        jsonEncoder.encode(text, written);
        Panda::ScriptListComponentDto fromText;
        Rain::JsonDecoder jsonDecoder;
        const bool textRead = jsonDecoder.decode(text, fromText);
        report("a list field survives the world file", textRead && same(fromText));

        std::stringstream binary(std::ios::in | std::ios::out | std::ios::binary);
        Rain::BinaryEncoder binaryEncoder;
        binaryEncoder.encode(binary, written);
        Panda::ScriptListComponentDto fromBinary;
        Rain::BinaryDecoder binaryDecoder;
        const bool binaryRead = binaryDecoder.decode(binary, fromBinary);
        report("a list field survives the binary world of a game", binaryRead && same(fromBinary));

        Panda::ReferenceCollector references;
        std::ostringstream sink;
        references.encode(sink, written);
        report(
            "every id of a list is a reference the cook sees",
            references.ids().count(Panda::UUID(101)) == 1 && references.ids().count(Panda::UUID(102)) == 1 &&
                references.ids().count(Panda::UUID(103)) == 1
        );
    }

    // Round trip of the world file: world → JSON → world → JSON. Catches a forgotten line in the
    // contribution of a component type (a field is written but not read, or vice versa) on the
    // whole world at once; the comparison is by entities (the registry traversal order of the
    // restored world is different). A component without a contribution (the plugin is not loaded)
    // survives the load and the save as is.
    std::printf("world file round trip\n");
    {
        const std::string first = saveWorldJson(*world);
        auto *restored = new Panda::World();
        report("world loads from json", loadWorldJson(*restored, first));
        const std::string second = saveWorldJson(*restored);
        delete restored;
        const std::map<uint32_t, std::string> firstEntities = entitiesJson(first);
        report("entities survive the round trip", firstEntities == entitiesJson(second) && !firstEntities.empty());
        // The order of a world file depends on the world alone (World::orderedChildren), not on
        // how the entities lie in memory: a world read and written again is the same text.
        report("a world saved twice is the same file", first == second);
        // Foreign component: plant an unknown key into the first entity of the file.
        Rain::Value document;
        Rain::parseJson(first, document);
        Rain::Value &entity = document.find("entities")->items()[0];
        const uint32_t foreignId = entity.find("id")->getUint();
        Rain::Value foreign = Rain::Value::object();
        foreign.add("fuel", 3);
        foreign.add("name", "rocket");
        entity.add("org.example/rocketComponent", std::move(foreign));
        auto *foreignWorld = new Panda::World();
        const bool foreignLoaded = loadWorldJson(*foreignWorld, Rain::writeJson(document));
        const bool foreignKept = foreignLoaded && foreignWorld->getById(foreignId).hasComponent<Panda::ForeignComponents>();
        const std::string resaved = saveWorldJson(*foreignWorld);
        delete foreignWorld;
        const std::map<uint32_t, std::string> resavedEntities = entitiesJson(resaved);
        const auto kept = resavedEntities.find(foreignId);
        report(
            "foreign component survives load and save",
            foreignKept && kept != resavedEntities.end() &&
                kept->second.find("\"org.example/rocketComponent\":{\"fuel\":3,\"name\":\"rocket\"}") != std::string::npos
        );
    }

    // The kinds a world uses one of (BaseComponents.hpp: the camera, the sun, the sky, the wind):
    // the main one is the one the world uses; making another the main one makes the first a
    // spare; one made by name next to the main one is a spare (the editor's Add Component, a
    // script, a paste), in a world without one it is the main one.
    std::printf("the main one of a kind\n");
    {
        auto *kinds = new Panda::World();
        const Panda::ComponentType *skyType = Panda::GameContext::getExtensions().components.find("skyComponent");
        Panda::Entity first = kinds->instantiateEntity();
        Panda::Entity second = kinds->instantiateEntity();
        skyType->create(first);
        skyType->create(second);
        report(
            "the first sky made by name is the main one, the next a spare",
            first.getComponent<Panda::SkyComponent>().isMain && !second.getComponent<Panda::SkyComponent>().isMain &&
                kinds->findMain<Panda::SkyComponent>() == first
        );
        kinds->setMain(*skyType, second);
        report(
            "setMain makes the others spares",
            !first.getComponent<Panda::SkyComponent>().isMain && kinds->findMain<Panda::SkyComponent>() == second
        );
        // A copy does not take the place of what the world uses: the duplicate of the main sky
        // is a spare, and the world goes on with the sky it had.
        Panda::Entity duplicate = kinds->duplicateEntity(second);
        report(
            "a duplicate of the main one is a spare",
            duplicate.isValid() && !duplicate.getComponent<Panda::SkyComponent>().isMain &&
                kinds->findMain<Panda::SkyComponent>() == second && kinds->findMains(*skyType).size() == 1
        );
        // …while a copy that comes into a world without a sky brings the sky of that world.
        auto *other = new Panda::World();
        Panda::Entity imported = other->importEntity(*kinds, second);
        report(
            "a copy is the main one of a world that had none",
            imported.isValid() && imported.getComponent<Panda::SkyComponent>().isMain &&
                other->findMain<Panda::SkyComponent>() == imported
        );
        delete other;
        delete kinds;
    }

    // The settings of the project a game reads (the cost of a frame) go into its manifest — a
    // binary file, the game reads no JSON — and come back from it whole.
    std::printf("the settings of the project in the manifest\n");
    {
        Panda::TypeContext project;
        Panda::SettingsMapper::reset(Panda::SettingsScope::Project, project);
        project.get<Panda::ShadowSettings>().distance = 42.f;
        project.get<Panda::AmbientOcclusionSettings>().slices = 5;
#if PANDA_SMOKE_HAS_TERRAIN
        project.get<Panda::FloraDistances>().grass = 123.f;
#endif
        Panda::RuntimeManifest written;
        written.worldPath = "Assets/world.world";
        written.projectSettings = Panda::SettingsMapper::encodeGameSettings(project);
        std::stringstream file(std::ios::in | std::ios::out | std::ios::binary);
        Rain::BinaryEncoder().encode(file, written);
        Panda::RuntimeManifest read;
        const bool manifestRead = Rain::BinaryDecoder().decode(file, read);
        Panda::TypeContext game;
        const bool loaded = manifestRead && Panda::SettingsMapper::decodeGameSettings(game, read.projectSettings);
        report(
            "the settings of the project survive the manifest",
            loaded && read.worldPath == written.worldPath && game.get<Panda::ShadowSettings>().distance == 42.f &&
                game.get<Panda::AmbientOcclusionSettings>().slices == 5
#if PANDA_SMOKE_HAS_TERRAIN
                && game.get<Panda::FloraDistances>().grass == 123.f
#endif
        );
        Panda::TypeContext broken;
        broken.get<Panda::ShadowSettings>().distance = 7.f;
        report(
            "settings that are not an object of the format give the defaults",
            !Panda::SettingsMapper::decodeGameSettings(broken, "not binary Rain") &&
                broken.get<Panda::ShadowSettings>().distance == Panda::ShadowSettings{}.distance
        );
    }

#ifdef PND_EDITOR
    // Worlds placed in worlds (context/instances.md): an instance is an entry in a file and
    // entities in a world; it follows its world except in what it differs in; what differs is
    // found when the file is written. None of this is seen in a picture.
    std::printf("instances\n");
    {
        using Panda::UUID;
        const auto entity = [](const char *name, uint32_t id, uint32_t parent, const char *children, float y, const char *more) {
            char text[2048];
            std::snprintf(
                text, sizeof(text),
                "{\"id\":%u,\"tagComponent\":{\"tag\":\"%s\"},\"relationshipComponent\":{\"parent\":%u,\"children\":[%s]},"
                "\"transformComponent\":{\"position\":{\"x\":0,\"y\":%g,\"z\":0},\"rotation\":{\"x\":0,\"y\":0,\"z\":0,\"w\":1},"
                "\"scale\":{\"x\":1,\"y\":1,\"z\":1}}%s}",
                id, name, parent, children, y, more
            );
            return std::string(text);
        };
        const auto light = [](float intensity, float radius) {
            char text[512];
            std::snprintf(
                text, sizeof(text),
                ",\"scriptListComponent\":{\"scripts\":[]},\"pointLightComponent\":{\"color\":{\"x\":1,\"y\":1,\"z\":1,\"w\":1},"
                "\"intensity\":%g,\"radius\":%g,\"isEnabled\":true,\"coneAngle\":0,\"coneSoftness\":0.25,\"castShadows\":false}",
                intensity, radius
            );
            return std::string(text);
        };
        const std::string noScripts = ",\"scriptListComponent\":{\"scripts\":[]}";
        // A lamp: a root whose script names the bulb under it, the bulb with a light, a shade.
        const std::string blink = ",\"scriptListComponent\":{\"scripts\":[{\"name\":\"Blink\",\"scriptFields\":["
                                  "{\"name\":\"bulb\",\"fieldId\":11,\"type\":2,\"value\":2},"
                                  "{\"name\":\"speed\",\"fieldId\":12,\"type\":1,\"value\":2}]}]}";
        const auto lamp = [&](float intensity, float radius, bool shade, bool cord) {
            std::string text = "{\"entities\":[" + entity("Lamp", 1, 0, shade ? "2,3" : cord ? "2,4" : "2", 0.f, blink.c_str()) + "," +
                               entity("Bulb", 2, 1, "", 2.f, light(intensity, radius).c_str());
            if (shade) { text += "," + entity("Shade", 3, 1, "", 2.5f, noScripts.c_str()); }
            if (cord) { text += "," + entity("Cord", 4, 1, "", 1.f, noScripts.c_str()); }
            return text + "]}";
        };
        const Panda::AssetId LAMP(9001), POST(9002), LOOP(9003);
        assetHandler->worlds[LAMP] = lamp(10.f, 5.f, true, false);
        // A post: a lamp nested in it, its bulb wider there.
        assetHandler->worlds[POST] =
            "{\"entities\":[" + entity("Post", 60, 0, "50", 0.f, noScripts.c_str()) +
            ",{\"id\":50,\"world\":9001,\"relationshipComponent\":{\"parent\":60,\"children\":[]},"
            "\"transformComponent\":{\"position\":{\"x\":0,\"y\":3,\"z\":0},\"rotation\":{\"x\":0,\"y\":0,\"z\":0,\"w\":1}},"
            "\"overrides\":[{\"entity\":2,\"pointLightComponent\":{\"radius\":9}}]}]}";
        // A world that holds itself.
        assetHandler->worlds[LOOP] =
            "{\"entities\":[" + entity("Loop", 70, 0, "71", 0.f, noScripts.c_str()) +
            ",{\"id\":71,\"world\":9003,\"relationshipComponent\":{\"parent\":70,\"children\":[]}}]}";
        const std::function<void(Panda::AssetId)> reload = [assetHandler](Panda::AssetId id) { assetHandler->reload(id); };

        const std::string place = "\"transformComponent\":{\"position\":{\"x\":5,\"y\":0,\"z\":0},\"rotation\":{\"x\":0,\"y\":0,\"z\":0,\"w\":1}}";
        // A street: its root, and under it the instances.
        const std::string file =
            "{\"entities\":[" + entity("Street", 1000, 0, "100,200,300,400", 0.f, noScripts.c_str()) +
            ",{\"id\":100,\"world\":9001,\"relationshipComponent\":{\"parent\":1000,\"children\":[101]}," + place +
            ",\"overrides\":[{\"entity\":2,\"pointLightComponent\":{\"intensity\":20}}]}," + entity("Sticker", 101, 100, "", 0.f, noScripts.c_str()) +
            ",{\"id\":200,\"world\":9001,\"relationshipComponent\":{\"parent\":1000,\"children\":[]}," + place + "}," +
            "{\"id\":300,\"world\":9002,\"relationshipComponent\":{\"parent\":1000,\"children\":[]}," + place +
            ",\"overrides\":[{\"entity\":[50,2],\"pointLightComponent\":{\"intensity\":33}}]}," +
            "{\"id\":400,\"world\":9999,\"relationshipComponent\":{\"parent\":1000,\"children\":[]}," + place +
            ",\"overrides\":[{\"entity\":7,\"tagComponent\":{\"tag\":\"Kept\"}}]}]}";

        auto *instances = new Panda::World();
        bool madeRoot = true;
        report("a world with instances loads", Panda::Instances::load(*instances, file, "Street", &madeRoot) && !madeRoot);
        const auto intensityOf = [](Panda::Entity entity) {
            return entity.isValid() && entity.hasComponent<Panda::PointLightComponent>() ? entity.getComponent<Panda::PointLightComponent>().intensity : -1.f;
        };
        const auto radiusOf = [](Panda::Entity entity) {
            return entity.isValid() && entity.hasComponent<Panda::PointLightComponent>() ? entity.getComponent<Panda::PointLightComponent>().radius : -1.f;
        };
        const auto bulbFieldOf = [](Panda::Entity entity) {
            if (!entity.isValid()) { return UUID(0); }
            auto &scripts = entity.getComponent<Panda::ScriptListComponent>().scripts;
            if (scripts.empty() || !scripts[0].hasField("bulb")) { return UUID(0); }
            const UUID *value = std::get_if<UUID>(&scripts[0].getField("bulb").value);
            return value != nullptr ? *value : UUID(0);
        };
        const UUID bulb100 = Panda::derivedEntityId(UUID(100), UUID(2));
        const UUID bulb200 = Panda::derivedEntityId(UUID(200), UUID(2));
        const UUID bulb300 = Panda::derivedEntityId(UUID(300), Panda::derivedEntityId(UUID(50), UUID(2)));
        report(
            "the entities of an instance are entities of the world, with ids derived from its root",
            instances->getById(bulb100).isValid() && instances->getById(bulb200).isValid() && instances->getById(UUID(100)).getName() == "Lamp" &&
                instances->getById(bulb100).getParent() == instances->getById(UUID(100))
        );
        report("an instance has what it overrides, another one what its world has",
               intensityOf(instances->getById(bulb100)) == 20.f && intensityOf(instances->getById(bulb200)) == 10.f);
        report("a reference inside a placed world names the entity of the instance",
               bulbFieldOf(instances->getById(UUID(100))) == bulb100 && bulbFieldOf(instances->getById(UUID(200))) == bulb200);
        report("an entity added under an instance stands under it",
               instances->getById(UUID(101)).isValid() && instances->getById(UUID(101)).getParent() == instances->getById(UUID(100)));
        report(
            "a world nested in a placed world: what the outer one overrides, and what the world overrides by the path",
            radiusOf(instances->getById(bulb300)) == 9.f && intensityOf(instances->getById(bulb300)) == 33.f
        );
        report("an instance of a world that is not there is one entity", instances->getById(UUID(400)).isValid());

        // The file again: every instance is one entry that holds what differs and nothing else.
        const std::string saved = Panda::Instances::save(*instances);
        const std::map<uint32_t, std::string> entries = entitiesJson(saved);
        const auto entryOf = [&entries](uint32_t id) {
            const auto found = entries.find(id);
            return found != entries.end() ? found->second : std::string();
        };
        report("a file holds an entry per instance, not its entities", entries.size() == 6 && entries.contains(100) && entries.contains(101));
        report(
            "an entry holds the name and the place of the instance, what it differs in and nothing else",
            entryOf(100) ==
                "{\"id\":100,\"world\":9001,\"relationshipComponent\":{\"parent\":1000,\"children\":[101]},"
                "\"tagComponent\":{\"tag\":\"Lamp\"},"
                "\"transformComponent\":{\"position\":{\"x\":5.0,\"y\":0.0,\"z\":0.0},\"rotation\":{\"x\":0.0,\"y\":0.0,\"z\":0.0,\"w\":1.0}},"
                "\"overrides\":[{\"entity\":2,\"pointLightComponent\":{\"intensity\":20.0}}]}"
        );
        report("an entity of a nested world is named by the ids on the way down",
               entryOf(300).find("\"overrides\":[{\"entity\":[50,2],\"pointLightComponent\":{\"intensity\":33.0}}]") != std::string::npos);
        report("the entry of a missing world is written back as it was read",
               entryOf(400).find("\"world\":9999") != std::string::npos &&
                   entryOf(400).find("\"overrides\":[{\"entity\":7,\"tagComponent\":{\"tag\":\"Kept\"}}]") != std::string::npos);
        auto *again = new Panda::World();
        const bool reloaded = Panda::Instances::load(*again, saved, "Street");
        report("a world with instances saved twice is the same file", reloaded && Panda::Instances::save(*again) == saved);
        delete again;

        // The lamp changes: brighter, wider, the shade gone, a cord come. Every instance
        // follows, except in what it differs in.
        assetHandler->worlds[LAMP] = lamp(15.f, 7.f, false, true);
        const UUID shade200 = Panda::derivedEntityId(UUID(200), UUID(3));
        const bool shadeBefore = instances->getById(shade200).isValid();
        Panda::Instances::worldChanged(LAMP, {instances}, reload);
        report(
            "a changed world reaches its instances, an override stays",
            intensityOf(instances->getById(bulb100)) == 20.f && radiusOf(instances->getById(bulb100)) == 7.f &&
                intensityOf(instances->getById(bulb200)) == 15.f && radiusOf(instances->getById(bulb200)) == 7.f
        );
        report("an entity the world lost leaves its instances, one it gained comes",
               shadeBefore && !instances->getById(shade200).isValid() && instances->getById(Panda::derivedEntityId(UUID(200), UUID(4))).isValid());
        report("the world that nests it follows too",
               radiusOf(instances->getById(bulb300)) == 9.f && intensityOf(instances->getById(bulb300)) == 33.f &&
                   instances->getById(Panda::derivedEntityId(UUID(300), Panda::derivedEntityId(UUID(50), UUID(4)))).isValid());
        report("a placed world that changed leaves the world as saved as it was", !instances->isChanged());

        // What differs, as the editor shows it; Revert and Apply.
        instances->getById(bulb200).getComponent<Panda::PointLightComponent>().radius = 3.f;
        Panda::Instances::Difference difference = Panda::Instances::differenceOf(instances->getById(bulb200));
        report("what an entity differs in is named by its component and its field",
               difference.isPart && difference.differs("pointLightComponent", "radius") && !difference.differs("pointLightComponent", "intensity") &&
                   !difference.differs("transformComponent", ""));
        Panda::Instances::Scope radius{instances->getById(bulb200), "pointLightComponent", "radius"};
        Panda::Instances::setEntry(instances->getById(UUID(200)), Panda::Instances::entryWithout(instances->getById(UUID(200)), radius));
        report("Revert puts the value of the placed world back",
               radiusOf(instances->getById(bulb200)) == 7.f && !Panda::Instances::differenceOf(instances->getById(bulb200)).any());
        // A field of a script: the difference is named by the script and the field, and taking
        // it back leaves the entity the scripts of its world — the list is read again, not joined.
        {
            Panda::Entity lamp200 = instances->getById(UUID(200));
            auto &scripts = lamp200.getComponent<Panda::ScriptListComponent>().scripts;
            if (!scripts.empty() && scripts[0].hasField("speed")) { scripts[0].getField("speed").value = 9.f; }
            const bool named = Panda::Instances::differenceOf(lamp200).differs("scriptListComponent", "scripts/Blink/scriptFields/speed");
            Panda::Instances::Scope speed{lamp200, "scriptListComponent", "scripts/Blink/scriptFields/speed"};
            Panda::Instances::setEntry(lamp200, Panda::Instances::entryWithout(lamp200, speed));
            auto &after = lamp200.getComponent<Panda::ScriptListComponent>().scripts;
            const float *value = after.size() == 1 && after[0].hasField("speed") ? std::get_if<float>(&after[0].getField("speed").value) : nullptr;
            report("a script field taken back leaves the scripts of its world, once",
                   named && value != nullptr && *value == 2.f && bulbFieldOf(lamp200) == bulb200);
        }
        // The entity of a subtree by its name.
        const auto named = [instances](UUID rootId, const std::string &name) {
            std::vector<Panda::Entity> pending{instances->getById(rootId)};
            while (!pending.empty()) {
                Panda::Entity at = pending.back();
                pending.pop_back();
                if (!at.isValid()) { continue; }
                if (at.getName() == name) { return at; }
                for (UUID child : at.getChildEntities()) { pending.push_back(instances->getById(child)); }
            }
            return Panda::Entity();
        };
        // What was put under an instance in the world is an addition: the instance differs from
        // its world by it — and an instance of another world put there is one too.
        {
            Panda::Entity sticker = instances->getById(UUID(101));
            const Panda::Instances::Addition addition = Panda::Instances::additionOf(sticker);
            const Panda::Instances::Difference rootDifference = Panda::Instances::differenceOf(instances->getById(UUID(100)));
            report("an entity put under an instance is an addition: the instance differs by it",
                   addition.instance == instances->getById(UUID(100)) && addition.top == sticker && rootDifference.added.size() == 1 &&
                       rootDifference.added.front().id == UUID(101) && Panda::Instances::differenceCount(instances->getById(UUID(100))) == 2);
        }
        const Panda::AssetId TAG(9005);
        assetHandler->worlds[TAG] = "{\"entities\":[" + entity("Tag", 1, 0, "", 0.f, noScripts.c_str()) + "]}";
        Panda::EntityPlacement underBulb;
        underBulb.parent = instances->getById(bulb100);
        instances->instantiate(Panda::AssetRef<Panda::WorldAsset>(TAG), UUID(0), underBulb);
        instances->getById(UUID(100)).setName("Hall Lamp"); // what an instance is called is its own, like where it stands
        const Panda::Instances::Applied applied = Panda::Instances::apply(instances->getById(UUID(100)), {}, assetHandler->worlds[LAMP]);
        report("Apply writes the difference into the file of the placed world", applied.any() && applied.file.find("\"intensity\": 20.0") != std::string::npos);
        assetHandler->worlds[LAMP] = applied.file;
        Panda::Instances::worldChanged(LAMP, {instances}, reload);
        report("after Apply the other instances have the value and the applied one differs in nothing",
               intensityOf(instances->getById(bulb200)) == 20.f && Panda::Instances::differenceCount(instances->getById(UUID(100))) == 0);
        report("the name of an instance is not applied, and not taken from it by its world",
               applied.file.find("Hall Lamp") == std::string::npos && instances->getById(UUID(100)).getName() == "Hall Lamp" &&
                   instances->getById(UUID(200)).getName() == "Lamp");
        report("the sticker added under the instance became an entity of its world",
               applied.file.find("\"tag\": \"Sticker\"") != std::string::npos && named(UUID(200), "Sticker").isValid() &&
                   Panda::Instances::instanceRoot(named(UUID(100), "Sticker")) == instances->getById(UUID(100)) && applied.reidentified);
        {
            const Panda::Entity tag200 = named(UUID(200), "Tag");
            report("an instance put under an instance is nested in its world after Apply",
                   applied.file.find("\"world\": 9005") != std::string::npos && tag200.isValid() &&
                       Panda::Instances::instanceRoot(tag200) == instances->getById(UUID(200)) &&
                       tag200.getComponent<Panda::InstanceComponent>().world == TAG && Panda::Instances::differenceCount(instances->getById(UUID(100))) == 0);
        }

        // Apply Forced: the other instances lose what they had at the applied place — the Revert
        // of that place — in an open world and in the text of a file, the lamp nested in a post too.
        {
            instances->getById(bulb200).getComponent<Panda::PointLightComponent>().intensity = 44.f;
            instances->getById(bulb300).getComponent<Panda::PointLightComponent>().intensity = 46.f;
            instances->getById(bulb100).getComponent<Panda::PointLightComponent>().intensity = 55.f;
            const std::string before = Panda::Instances::save(*instances);
            const Panda::Instances::Scope intensity{instances->getById(bulb100), "pointLightComponent", "intensity"};
            const Panda::Instances::Applied forced = Panda::Instances::apply(instances->getById(UUID(100)), intensity, assetHandler->worlds[LAMP]);
            std::string stripped;
            const bool strippedFile = Panda::Instances::stripApplied(forced, before, stripped);
            const std::map<uint32_t, std::string> lines = strippedFile ? entitiesJson(stripped) : std::map<uint32_t, std::string>();
            const bool fileLost = lines.contains(200) && lines.contains(300) && lines.at(200).find("intensity") == std::string::npos &&
                                  lines.at(300).find("intensity") == std::string::npos && before.find("46.0") != std::string::npos;
            assetHandler->worlds[LAMP] = forced.file;
            Panda::Instances::worldChanged(LAMP, {instances}, reload, &forced);
            report("Apply Forced: the other instances lose what they had at the place, in a file and in an open world, nested ones too",
                   forced.any() && fileLost && intensityOf(instances->getById(bulb100)) == 55.f &&
                       intensityOf(instances->getById(bulb200)) == 55.f && intensityOf(instances->getById(bulb300)) == 55.f);
        }
        // Put Back: a moved entity stands where its world has it, as its world has it there.
        {
            Panda::Entity cord = instances->getById(Panda::derivedEntityId(UUID(200), UUID(4)));
            instances->setParent(cord, instances->getById(bulb200), /*keepWorldTransform*/ true);
            const bool moved = Panda::Instances::differenceOf(cord).moved;
            const Panda::Instances::Scope back{cord, "parent", ""};
            Panda::Instances::setEntry(instances->getById(UUID(200)), Panda::Instances::entryWithout(instances->getById(UUID(200)), back));
            report("Put Back brings a moved entity back under its parent in its world, as the world has it",
                   moved && cord.getParent() == instances->getById(UUID(200)) && !Panda::Instances::differenceOf(cord).any());
        }
        // Apply of one addition: it alone goes into the placed world, and every instance gets it.
        {
            Panda::Entity badge = instances->instantiateEntity();
            badge.setName("Badge");
            instances->setParent(badge, instances->getById(UUID(200)), /*keepWorldTransform*/ false);
            instances->getById(bulb200).getComponent<Panda::PointLightComponent>().radius = 2.f; // stays the instance's own
            const Panda::Instances::Applied one = Panda::Instances::apply(instances->getById(UUID(200)), {badge, "", ""}, assetHandler->worlds[LAMP]);
            assetHandler->worlds[LAMP] = one.file;
            Panda::Instances::worldChanged(LAMP, {instances}, reload);
            report("Apply of one addition takes it alone into the placed world, and every instance gets it",
                   one.any() && one.file.find("Badge") != std::string::npos && named(UUID(100), "Badge").isValid() &&
                       Panda::Instances::instanceRoot(named(UUID(200), "Badge")) == instances->getById(UUID(200)) &&
                       radiusOf(instances->getById(bulb200)) == 2.f && radiusOf(instances->getById(bulb100)) != 2.f);
        }
        // An addition that holds the placed world is not applied into it: it would hold itself.
        {
            Panda::EntityPlacement underRoot;
            underRoot.parent = instances->getById(UUID(200));
            Panda::Entity post = instances->instantiate(Panda::AssetRef<Panda::WorldAsset>(POST), UUID(0), underRoot);
            const Panda::Instances::Applied loop = Panda::Instances::apply(instances->getById(UUID(200)), {post, "", ""}, assetHandler->worlds[LAMP]);
            report("an addition that holds the placed world is not applied into it", post.isValid() && !loop.any());
            instances->destroy(post);
        }

        // Copies: a new instance, a duplicate of one — each points at its own entities.
        Panda::Entity made = instances->instantiate(Panda::AssetRef<Panda::WorldAsset>(LAMP));
        const UUID madeBulb = made.isValid() ? Panda::derivedEntityId(made.getId(), UUID(2)) : UUID(0);
        report("a new instance: its entities by derived ids, its references its own",
               made.isValid() && instances->getById(madeBulb).isValid() && bulbFieldOf(made) == madeBulb);
        Panda::Entity copy = instances->duplicateEntity(instances->getById(UUID(100)));
        const UUID copyBulb = copy.isValid() ? Panda::derivedEntityId(copy.getId(), UUID(2)) : UUID(0);
        report("a duplicate of an instance is an instance of its own",
               copy.isValid() && instances->getById(copyBulb).isValid() && bulbFieldOf(copy) == copyBulb &&
                   Panda::Instances::instanceRoot(instances->getById(copyBulb)) == copy);

        // A world that holds itself is refused, not followed forever.
        auto *loop = new Panda::World();
        const bool loopLoaded = Panda::Instances::load(
            *loop, "{\"entities\":[{\"id\":500,\"world\":9003,\"relationshipComponent\":{\"parent\":0,\"children\":[]}}]}", "Loop"
        );
        report("a world that holds itself is refused", loopLoaded && loop->getById(UUID(500)).isValid());
        delete loop;

        // A file a tool wrote with several entities at the top is read under a root made for
        // them, named after the file — with the same id at every read, so that the instances of
        // that world agree before and after the save that writes the root.
        {
            const std::string tops = "{\"entities\":[" + entity("A", 1, 0, "", 0.f, noScripts.c_str()) + "," +
                                     entity("B", 2, 0, "", 0.f, noScripts.c_str()) + "]}";
            Panda::World first, second;
            bool madeFirst = false, madeSecond = false;
            Panda::Instances::load(first, tops, "Yard", &madeFirst);
            Panda::Instances::load(second, tops, "Yard", &madeSecond);
            const std::vector<UUID> firstTop = first.orderedChildren(UUID(0)), secondTop = second.orderedChildren(UUID(0));
            const Panda::Entity made = firstTop.size() == 1 ? first.getById(firstTop.front()) : Panda::Entity();
            report("several entities at the top of a file stand under one root made for them, the same at every read",
                   madeFirst && madeSecond && made.isValid() && made.getName() == "Yard" && secondTop == firstTop &&
                       first.getById(UUID(1)).getParent() == made && first.isChanged());
        }

        // The patch of an object: a list of named things is compared by name.
        Rain::Value base, value, patch;
        Rain::parseJson("{\"scripts\":[{\"name\":\"A\",\"speed\":1,\"at\":{\"x\":1,\"y\":2}},{\"name\":\"B\",\"speed\":2}],\"list\":[1,2]}", base);
        Rain::parseJson("{\"scripts\":[{\"name\":\"A\",\"speed\":5,\"at\":{\"x\":1,\"y\":3}},{\"name\":\"C\",\"speed\":3}],\"list\":[1,2]}", value);
        const bool differs = Panda::Instances::diff(base, value, patch);
        report("a list of named things is compared by name, a vector as one value",
               differs && Rain::writeJson(patch) ==
                              "{\"scripts\":{\"A\":{\"speed\":5,\"at\":{\"x\":1,\"y\":3}},\"C\":{\"speed\":3},\"B\":null}}");
        Panda::Instances::merge(base, patch);
        report("a patch merged into its base gives the value", base == value);

#if PANDA_SMOKE_HAS_TERRAIN && PANDA_SMOKE_HAS_PHYSICS
        // A tree of a terrain is a copy of a world that no entity stands for: the colliders of
        // the world are shapes of the body of the terrain, where the tree stands, at its turn
        // and its size. Nothing of it is seen in a picture. (The terrain and the physics are
        // modules: the build without modules skips it.)
        {
            const Panda::AssetId TREE(9004);
            const std::string trunk = noScripts + ",\"capsuleCollider3dComponent\":{\"isSensor\":false,"
                                                  "\"offset\":{\"x\":0,\"y\":0,\"z\":0},\"radius\":0.5,\"halfHeight\":1.5,"
                                                  "\"density\":1,\"friction\":0.5,\"restitution\":0}";
            // The trunk stands 2 m above the root of the world.
            assetHandler->worlds[TREE] = "{\"entities\":[" + entity("Tree", 1, 0, "2", 0.f, noScripts.c_str()) + "," +
                                          entity("Trunk", 2, 1, "", 2.f, trunk.c_str()) + "]}";
            Panda::FloraSettings flora;
            Panda::TreeLayer layer;
            layer.id = 1;
            layer.world = Panda::AssetRef<Panda::Asset>(TREE);
            flora.trees.push_back(layer);
            Panda::FloraPoints trees;
            Panda::FloraPoint tree;
            tree.x = 10.f;
            tree.z = 12.f;
            tree.yaw = 0.7f;
            tree.scale = 2.f;
            tree.layer = 1;
            trees.add(tree);
            auto *forest = new Panda::World();
            Panda::Entity ground = forest->instantiateEntity();
            ground.getTransform().setPosition({100.f, 5.f, 100.f});
            auto &groundTerrain = ground.addComponent<Panda::TerrainComponent>();
            groundTerrain.terrain = Panda::GameContext::getAssetHandler()
                                        ->createRuntimeAsset<Panda::TerrainAsset>(Panda::TerrainData::makeFlat(32, 32, 1.f), flora, trees)
                                        .asBaseAsset();
            groundTerrain.physicsEnabled = true;
            forest->startRunning();
            Panda::Physics3D *physics = forest->findContext<Panda::Physics3D>();
            Panda::Entity touched;
            const auto fall = [&](float x, float z) {
                Panda::RaycastHit3D hit;
                if (physics == nullptr || !physics->raycast(Panda::Vec3(x, 100.f, z), Panda::Vec3(0.f, -1.f, 0.f), 200.f, Panda::Entity(), hit)) {
                    return -1000.f;
                }
                touched = hit.entity;
                return hit.point.y;
            };
            // The ground is at 5. The tree is twice its size: the trunk 4 m above the ground, a
            // capsule of 3 m to each side and a radius of 1 — its top is 8 m above the ground.
            const float aside = fall(120.f, 120.f);
            const float atTree = fall(110.f, 112.f);
            report("the trees of a layer of a world collide where they stand",
                   std::abs(atTree - 13.f) < 0.05f && std::abs(aside - 5.f) < 0.05f && touched == ground);
            forest->finishRunning();
            delete forest;
        }
#endif

        delete instances;
        Panda::Instances::clear();
    }
#endif

    // The shadow of the cube (x ∈ [-1..1], y ∈ [0.5..2.5]) from the sun at +x at 45° lies at
    // x ∈ [-3.5..-1.5].
    const auto check = [&](const char *name, bool ok, float shadowed, float lit, float far) {
        std::printf("  [%s] %-34s shadow=%6.1f lit=%6.1f far=%6.1f\n", ok ? " OK " : "FAIL", name, shadowed, lit, far);
        if (!ok) { failures++; }
    };

    std::printf("shadows enabled\n");
    renderAndRead();
    float shadowed = sampleGround(pixels, viewProj, -2.5f);
    float lit = sampleGround(pixels, viewProj, 4.f);
    float far = sampleGround(pixels, viewProj, -5.5f);
    check("ground under cube shadow is dark", shadowed < lit * 0.6f && lit > 40.f, shadowed, lit, far);
    check("ground past the shadow is lit", far > lit * 0.85f, shadowed, lit, far);

    // The light of the sky follows its material (Panda::SkyMap): when a field of the sky
    // material changes, the sky is drawn into its map again and its light is baked again — a
    // light baked once would keep the first sky, and a picture taken of one sky would not tell.
    // The shade is lit by the sky alone (and a little flat ambient): it goes dark with a sky
    // turned down, and comes back with it.
    std::printf("the light of the sky follows its material\n");
    {
        Panda::MaterialAsset &skyMaterial = *Panda::StaticResources::defaultSkyMaterial;
        const float shadeByDay = sampleGround(pixels, viewProj, -2.5f, 2);
        const Panda::MaterialField exposure = skyMaterial.getField("exposure");
        skyMaterial.setFieldValue("exposure", 0.f);
        renderAndRead();
        const float shadeDark = sampleGround(pixels, viewProj, -2.5f, 2);
        skyMaterial.restoreField(exposure);
        renderAndRead();
        const float shadeBack = sampleGround(pixels, viewProj, -2.5f, 2);
        std::printf("    blue of the shade %.1f, under a sky turned down %.1f, with the sky back %.1f\n", shadeByDay,
                    shadeDark, shadeBack);
        report("the shade goes dark with the sky", shadeDark < shadeByDay * 0.6f);
        report("the shade comes back with the sky", std::abs(shadeBack - shadeByDay) < 2.f);
    }

    std::printf("shadows disabled\n");
    Panda::Entity sunEntity = world->findByTag("Sun");
    Panda::ShadowSettings &shadowSettings = Panda::GameContext::getProjectSettings().get<Panda::ShadowSettings>();
    sunEntity.getComponent<Panda::DirectionalLightComponent>().castShadows = false;
    renderAndRead();
    shadowed = sampleGround(pixels, viewProj, -2.5f);
    lit = sampleGround(pixels, viewProj, 4.f);
    far = sampleGround(pixels, viewProj, -5.5f);
    check("no shadow without shadows", shadowed > lit * 0.85f && lit > 40.f, shadowed, lit, far);

    std::printf("shadows enabled, 1 cascade of 512\n");
    sunEntity.getComponent<Panda::DirectionalLightComponent>().castShadows = true;
    shadowSettings.cascadeCount = 1;
    shadowSettings.tileSize = 512;
    renderAndRead();
    shadowed = sampleGround(pixels, viewProj, -2.5f);
    lit = sampleGround(pixels, viewProj, 4.f);
    far = sampleGround(pixels, viewProj, -5.5f);
    check("single cascade shadows the ground", shadowed < lit * 0.6f && lit > 40.f, shadowed, lit, far);

    // The caster has left all cascades (the depth passes are empty): the atlas must be cleared —
    // otherwise a ghost shadow remains from the previous frames.
    std::printf("caster moved away (atlas must clear)\n");
    shadowSettings.cascadeCount = 3;
    shadowSettings.tileSize = 1024;
    cubeEntity.getTransform().setPosition({400.f, 1.5f, 0.f});
    renderAndRead();
    shadowed = sampleGround(pixels, viewProj, -2.5f);
    lit = sampleGround(pixels, viewProj, 4.f);
    far = sampleGround(pixels, viewProj, -5.5f);
    check("no ghost shadow without casters", shadowed > lit * 0.85f && lit > 40.f, shadowed, lit, far);
    cubeEntity.getTransform().setPosition({0.f, 1.5f, 0.f});

    // Ortho camera (ZO: on Metal/D3D the NO ortho cuts off the near half of the volume): the
    // cascade slices are built from the 8 corners of the frustum — the shadow is in the same
    // places.
    std::printf("orthographic camera\n");
    const glm::mat4 orthoViewProj = glm::orthoZO(-7.f, 7.f, -7.f, 7.f, 0.1f, 100.f) * view;
    viewProj = orthoViewProj;
    skyViewProj = orthoViewProj;
    renderAndRead();
    shadowed = sampleGround(pixels, viewProj, -2.5f);
    lit = sampleGround(pixels, viewProj, 4.f);
    far = sampleGround(pixels, viewProj, -5.5f);
    check("ortho camera: shadow under cube", shadowed < lit * 0.6f && lit > 40.f, shadowed, lit, far);
    check("ortho camera: lit past the shadow", far > lit * 0.85f, shadowed, lit, far);

    // Stability under camera motion: the snap to a texel keeps the shadow map grid fixed in the
    // world — the shadow edge (x ≈ -3.5, the top of the cube) must not drift. A coarse tile (256)
    // makes a grid mismatch noticeable (~0.1 m per texel), the camera is low (a pixel is ~1.5 cm).
    // First a rotation of the view direction (the cascade slices travel after the camera).
    std::printf("camera look-around (shadow edge stability)\n");
    shadowSettings.tileSize = 256;
    const glm::mat4 lowProjection = perspectiveForBackend(glm::radians(60.f), 1.f, 0.1f, 100.f);
    const glm::vec3 lookCamera(2.f, 8.f, 6.f);
    cameraPosition = lookCamera;
    float edgeMin = 1e9f;
    float edgeMax = -1e9f;
    const glm::vec3 targets[] = {
        {-5.f, 0.f, -2.f}, {-3.f, 0.f, 0.f}, {-1.f, 0.f, 2.f}, {-3.f, 0.f, 3.f}, {-6.f, 0.f, 0.f}, {-3.f, 1.f, -1.f}
    };
    for (const glm::vec3 &target : targets) {
        viewProj = lowProjection * glm::lookAt(lookCamera, target, glm::vec3(0.f, 1.f, 0.f));
        skyViewProj = viewProj;
        renderAndRead();
        const float dark = sampleWorld(pixels, viewProj, glm::vec3(-2.5f, 0.f, 0.f));
        const float bright = sampleWorld(pixels, viewProj, glm::vec3(-4.5f, 0.f, 0.f));
        const float edge = shadowEdgeX(pixels, viewProj, -4.4f, -2.6f, (dark + bright) * 0.5f);
        std::printf(
            "  target (%.0f %.0f %.0f): edge x = %.3f (dark %.0f, lit %.0f)\n",
            target.x,
            target.y,
            target.z,
            edge,
            dark,
            bright
        );
        edgeMin = std::min(edgeMin, edge);
        edgeMax = std::max(edgeMax, edge);
    }
    check("shadow edge stable under look-around", edgeMax - edgeMin < 0.02f, edgeMin, edgeMax, edgeMax - edgeMin);

#if PANDA_SMOKE_HAS_TERRAIN
    // The receiver is the TERRAIN (LOD grid, terrain.frag), the camera moves EVERY FRAME without
    // pauses (like a flight in the editor): the edge of the cube shadow on the ground must stand
    // still. The plane is removed. Only with the Terrain module (the build without modules skips it).
    std::printf("terrain receiver, continuous camera motion (shadow edge stability)\n");
    shadowSettings.tileSize = 512;
    Panda::Entity groundEntity = world->findByTag("Ground");
    if (groundEntity.isValid()) { world->destroy(groundEntity); }
    {
        // 96×96 m, a 1 m cell, gentle hills ±0.4 m; the center is at the world origin.
        Panda::TerrainData data = Panda::TerrainData::makeFlat(96, 96, 1.f);
        for (uint32_t z = 0; z <= 96; z++) {
            for (uint32_t x = 0; x <= 96; x++) {
                const float height =
                    0.4f * std::sin(static_cast<float>(x) * 0.31f) * std::cos(static_cast<float>(z) * 0.23f);
                data.setHeightAt(x, z, height);
            }
        }
        Panda::AssetRef<Panda::TerrainAsset> terrain =
            Panda::GameContext::getAssetHandler()->createRuntimeAsset<Panda::TerrainAsset>(data);
        Panda::Entity terrainEntity = world->instantiateEntity();
        terrainEntity.setName("Terrain");
        terrainEntity.getTransform().setPosition({-48.f, 0.f, -48.f});
        auto &terrainComponent = terrainEntity.addComponent<Panda::TerrainComponent>();
        terrainComponent.terrain = terrain.asBaseAsset();
        terrainComponent.physicsEnabled = false;
    }
    cubeEntity.getTransform().setPosition({0.f, 1.5f, 0.f});
    // The ground height on the measurement line is known analytically (x + 48, z + 48 in local
    // space).
    const auto groundHeight = [](float worldX) {
        return 0.4f * std::sin((worldX + 48.f) * 0.31f) * std::cos(48.f * 0.23f);
    };
    // The edge along x at y = h(x): projection of the points with the real surface height. No
    // crossing — no edge: the terrain is not on screen yet, or there is no shadow on it.
    const auto terrainEdgeX = [&](const std::vector<uint8_t> &frame, const glm::mat4 &vp) -> std::optional<float> {
        const auto brightnessAt = [&](float x) { return sampleWorld(frame, vp, glm::vec3(x, groundHeight(x), 0.f)); };
        const float dark = brightnessAt(-2.5f);
        const float bright = brightnessAt(-4.5f);
        const float mid = (dark + bright) * 0.5f;
        const float x0 = -4.4f;
        const float step = (-2.6f - x0) / 200.f;
        float previous = brightnessAt(x0);
        for (int i = 1; i <= 200; i++) {
            const float x = x0 + step * static_cast<float>(i);
            const float current = brightnessAt(x);
            if ((previous - mid) * (current - mid) <= 0.f && previous != current) {
                return x - step + step * (mid - previous) / (current - previous);
            }
            previous = current;
        }
        return std::nullopt;
    };
    // The LOD grid builds in a background wave plus a per-frame budget: wait until the receiver is
    // on screen (the shadow edge is found on the terrain), with a cap. A slow machine (the CI
    // runner) needs more than any fixed number of frames.
    cameraPosition = lookCamera;
    viewProj = lowProjection * glm::lookAt(lookCamera, glm::vec3(-3.f, 0.f, 0.f), glm::vec3(0.f, 1.f, 0.f));
    skyViewProj = viewProj;
    int warmupRounds = 0;
    bool terrainOnScreen = false;
    while (!terrainOnScreen && warmupRounds < 200) {
        renderAndRead();
        warmupRounds++;
        terrainOnScreen = terrainEdgeX(pixels, viewProj).has_value();
    }
    check("terrain receiver built and on screen", terrainOnScreen, static_cast<float>(warmupRounds), 0.f, 0.f);
    constexpr int MOTION_FRAMES = 12;
    std::vector<std::vector<uint8_t>> motionFrames(MOTION_FRAMES, std::vector<uint8_t>(TARGET_SIZE * TARGET_SIZE * 4));
    std::vector<RawFrame> motionRaw(MOTION_FRAMES);
    std::vector<glm::mat4> motionViewProj(MOTION_FRAMES);
    uint32_t lastReady = 0;
    // A projection like that of the editor camera: near 0.1, far 20000, a wide aspect. The inverse
    // matrix of such a perspective is ill-conditioned in float: the far corners float by percents —
    // if the cascades are built from them, the sphere radius breathes and the shadow edges jitter
    // in motion (the 1 cm threshold catches it: with the error it was ~1.5 cm on the cube near the
    // cascade center, at the cascade edge — up to 2 texels).
    const glm::mat4 editorLikeProjection = perspectiveForBackend(glm::radians(60.f), 1.78f, 0.1f, 20000.f);
    for (int frame = 0; frame < MOTION_FRAMES; frame++) {
        // ~4 cm per frame diagonally — centimeter fractions of a texel every frame.
        const glm::vec3 movedCamera = lookCamera + glm::vec3(0.037f, 0.011f, -0.023f) * static_cast<float>(frame);
        cameraPosition = movedCamera;
        viewProj = editorLikeProjection * glm::lookAt(movedCamera, glm::vec3(-3.f, 0.f, 0.f), glm::vec3(0.f, 1.f, 0.f));
        skyViewProj = viewProj;
        motionViewProj[frame] = viewProj;
        drawWorld();
        lastReady = readScene(motionRaw[frame]);
        Fern::pollEvents();
        Miren::frame();
    }
    while (Miren::getFrameNumber() <= lastReady) {
        drawWorld();
        Fern::pollEvents();
        Miren::frame();
    }
    for (int frame = 0; frame < MOTION_FRAMES; frame++) { resolve(motionRaw[frame], motionFrames[frame]); }
    edgeMin = 1e9f;
    edgeMax = -1e9f;
    bool edgeInEveryFrame = true;
    for (int frame = 0; frame < MOTION_FRAMES; frame++) {
        const std::optional<float> edge = terrainEdgeX(motionFrames[frame], motionViewProj[frame]);
        if (!edge) {
            std::printf("  frame %2d: no shadow edge on the terrain\n", frame);
            edgeInEveryFrame = false;
            continue;
        }
        std::printf("  frame %2d: edge x = %.3f\n", frame, *edge);
        edgeMin = std::min(edgeMin, *edge);
        edgeMax = std::max(edgeMax, *edge);
    }
    check(
        "terrain: edge stable under continuous motion",
        edgeInEveryFrame && edgeMax - edgeMin < 0.01f,
        edgeMin,
        edgeMax,
        edgeMax - edgeMin
    );
    shadowSettings.tileSize = 1024;
#endif

    for (int frame = 0; frame < 2; frame++) {
        Fern::pollEvents();
        Miren::frame();
    }
    delete world;
    delete worldView;
    Panda::StaticResources::deinitStaticResources();
    assetHandler->cleanup();
    Panda::GameContext::setAssetHandler(nullptr);
    delete assetHandler;
    Fern::pollEvents();
    Miren::frame();
    delete application;
    Miren::terminate();
    Fern::disposeWindow(window);
    Fern::terminate();

    std::printf("%s (%d failure(s))\n", failures == 0 ? "PASSED" : "FAILED", failures);
    return failures == 0 ? 0 : 1;
}
