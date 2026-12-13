#pragma once

#include "Panda/Assets/MaterialAsset.hpp"
#include "Panda/Assets/TextureAsset.hpp"
#include "Panda/Renderer/FloraCrown.hpp"
#include "Panda/Renderer/InstancedModel.hpp"

#include <Miren/Miren.hpp>
#include <glm/glm.hpp>
#include <memory>
#include <vector>

namespace Panda {

// Automatic baking of impostor atlases for flora models (InstancedModel — an imported mesh, or
// the meshes of a prefab, each at its place): the plant as seen from TILES view
// angles around the vertical axis, into two atlases — color (premultiplied: rgb·coverage,
// α = silhouette) and world normals (for a veg_crown crown — the normal of EVERY leaf in its
// own pass: the billboard is lit by the same foliage and the same Cook-Torrance as the mesh).
// Mips (levels 0..4) are built by generateTextureMipmaps after the last view angle —
// noise-free minification in the distance. One view angle is baked per frame into its own
// views (before the scene), the cache is keyed by the model and the material set; changing the
// layer's materials gives a new entry. No hand-made images: the atlas always matches the model.
// A crown that has seasons (veg_crown, panda/season.hlsli) is baked again when the year of the
// scene (SceneSeason) gives it another look; the billboards keep the atlas they have until the
// new one is whole.
class FloraImposter {
public:
    static constexpr int TILES = 8; // view angles around the Y axis
    // Both atlases are 512: the per-leaf color variegation (a ~20 cm leaf = 4–6 texels on a
    // 10–20 m crown) and the normal of EVERY leaf survive the bake only from 512 up — at 256
    // they averaged into a single tone and a flat normal. Memory is ~27 MB per species
    // (4096×512 atlases + mips), the bake is one-time, the runtime reads the mip by screen
    // density — no more expensive for distant billboards.
    static constexpr int COLOR_TILE_SIZE = 512;
    static constexpr int NORMAL_TILE_SIZE = 512;

    // A ready (or still baking) atlas for billboard rendering. The atlases are system
    // TextureAsset (stable ids): the billboard material takes them as ordinary TEXTURE fields.
    struct View {
        AssetRef<TextureAsset> colorAtlas;
        AssetRef<TextureAsset> normalAtlas;
        float width = 1.f;  // width of the view angle's frame in meters (covers the mesh rotation)
        float height = 1.f; // frame height = height of the mesh AABB
        float minY = 0.f;   // AABB bottom (the billboard base)
        // Crown surface of the species (metallic/roughness of the vegCrown material): the
        // billboard is lit by the same Cook-Torrance as the mesh crown — without them the
        // far zone was matte and responded to the sun differently.
        float crownMetallic = 0.f;
        float crownRoughness = 1.f;
        float crownTranslucency = 0.f; // leaf translucency (surfaceParams.z of the billboard)
        // The crown of the model as a volume (crownCenter / crownShape of the billboard): the
        // billboard fades the sun through the same ball the mesh crown does.
        FloraCrown crown;
        bool ready = false; // false — the first bake is still under way (do not draw billboards)

        // Makes the billboard material the billboard of this species: its atlases and their
        // frame, the surface and the crown it is lit by. Where the camera is and where the
        // billboards fade (cameraLocal, fadeParams) is for the one who draws them to say.
        void applyTo(MaterialAsset &billboard) const;
    };

    FloraImposter() = default;
    ~FloraImposter();
    FloraImposter(const FloraImposter &) = delete;
    FloraImposter &operator=(const FloraImposter &) = delete;

    // Atlas for the layer's model with its materials: the first request schedules the bake
    // (ready=false, draw the meshes for now). An empty model gives a view that is never ready.
    // Asked while a world is drawn: the season is the one applied for it (SceneSeason).
    View ensure(const InstancedModel &model);
    // The same for an imported mesh as a whole: a material for all of it, or those of its slots.
    View ensure(AssetRef<ImportedMeshAsset> mesh, AssetRef<MaterialAsset> overrideMaterial);

    // One view angle per frame (called by the flora renderer before the scene submit).
    void processBaking();

private:
    struct Entry {
        uint64_t stamp = 0;               // of the model (cache key)
        std::vector<AssetId> materialIds; // per part, as they were resolved (cache key)
        // Keeps the assets alive for the lifetime of the atlas (a rebake on change is a new entry).
        InstancedModel model;
        AssetRef<TextureAsset> colorAtlas;  // what the billboards read; none until the first bake is done
        AssetRef<TextureAsset> normalAtlas;
        // The render targets of the bake under way. They become the atlases a frame after the
        // last view angle, when their mips are built — a half-made atlas is never drawn.
        AssetRef<TextureAsset> bakeColorAtlas;
        AssetRef<TextureAsset> bakeNormalAtlas;
        Miren::TextureHandle colorDepth{MIREN_INVALID_HANDLE};
        Miren::TextureHandle normalDepth{MIREN_INVALID_HANDLE};
        Miren::FrameBufferHandle colorFb{MIREN_INVALID_HANDLE};
        Miren::FrameBufferHandle normalFb{MIREN_INVALID_HANDLE};
        bool baking = false;
        int bakedTiles = 0; // of the bake under way; == TILES → the targets wait for their mips
        glm::vec3 boundsMin{0.f};
        glm::vec3 boundsMax{1.f};
        float crownMetallic = 0.f;   // crown surface of the species (see View)
        float crownRoughness = 1.f;
        float crownTranslucency = 0.f;
        FloraCrown crown;
        // The seasons of the crown: the fields of its material named season* (seasonal,
        // seasonLeafOutStart ...). Not seasonal — an evergreen: one look the whole year.
        struct Season {
            bool seasonal = false;
            float leafOutStart = 0.f;
            float leafOutEnd = 0.f;
            float turnStart = 0.f;
            float turnEnd = 0.f;
            float turnLength = 0.f;
            float holdA = 0.f;
            float holdB = 0.f;
            float holdSpread = 0.f;
        };
        Season season;
        int seasonLook = 0; // of the atlases, or of the bake under way
    };

    // The look of the crown at a time of the year as a number: another number — another atlas.
    static int seasonLookOf(const Entry &entry, float year);
    void beginBake(Entry &entry);
    void bakeTile(Entry &entry, int tile);
    void releaseBakeResources(Entry &entry);

    std::vector<std::unique_ptr<Entry>> m_entries;
};

} // namespace Panda
