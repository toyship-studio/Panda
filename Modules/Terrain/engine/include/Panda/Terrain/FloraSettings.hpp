#pragma once

#include "Panda/Assets/Base/AssetRef.hpp"
#include "Panda/Base/Base.hpp"
#include "Panda/Base/ColorSpace.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace Panda {

// Terrain vegetation — two lists of different nature:
//   grass and bushes (GrassLayer) — small plants in great numbers: drawn up to the grass range,
//     beyond it the layer goes on as its far look (GrassGrain) on the ground itself. A layer
//     fills an area by rules and/or by the brush mask (the plants are scattered deterministically
//     and are not stored anywhere), or stands at points (FloraPoints of the grass list);
//   trees (TreeLayer) — each tree stands at its own point (FloraPoints of the tree list), the
//     layer describes only the tree kind; beyond the tree range a tree goes on as a billboard.

// The two lists of the vegetation. The layers of each list have ids of their own, and each list
// has its own points.
enum class FloraList : uint32_t {
    Grass = 0,
    Trees = 1,
};

// Kind of a grass layer.
enum class GrassKind : uint32_t {
    Tuft = 0, // built-in blades: their own vertex format, terrain wind, color — the grain of the layer
    Mesh = 1, // an authored mesh as mat4 instances: exported grass tufts, flowers, bushes
};

// Placement of a grass layer: rules (filters of soil/height/slope/noise patches), the brush
// (a channel of the terrain's painted mask — the artist's direct intent) or their combination —
// a procedural base on top of which the brush edits with priority (the channel stores an offset
// from the neutral 128: above — add plants, below — erase, including the procedural ones). Or
// points: every plant of the layer stands where it was put (the brush plants and erases them),
// and no rule but the ground under it applies. The slope is respected by the first three.
enum class GrassPlacement : uint32_t {
    Procedural = 0,
    Painted = 1,
    Combined = 2, // Procedural + Brush
    Points = 3,
};

// How a grass layer looks from afar, where its plants are no longer drawn: the ground takes
// the colors of the layer where the layer grows (TerrainFarView). Seen from above the far look
// is grains — a grain of the layer or the ground between the grains; seen along the ground the
// grains merge into the mean color. The same colors are the blades of a Tuft layer, so the near
// grass and the distance are of one hue.
// The colors are a hue at a comfortable picker brightness; the meadow brightness is brightness
// (an albedo multiplier in linear light, like baseColorFactor of a material): a dark meadow is
// set by it, not by black colors, at which the picker no longer holds the hue.
struct GrassGrain {
    Color root = Color(0.07f, 0.2f, 0.05f, 1.f);
    Color tip = Color(0.42f, 0.62f, 0.22f, 1.f);
    Color extra = Color(0.55f, 0.47f, 0.25f, 1.f); // grains of another color: dry blades, flowers
    float extraShare = 0.18f; // share of grains of the extra color (the rest — the root→tip gradient)
    float coverage = 0.8f;    // share of the ground the grains of the layer take where it grows in full
    float brightness = 1.f;   // albedo multiplier of the colors (0..1)

    // A color of the grain with brightness: picker sRGB → linear × brightness → sRGB (the
    // consumers — the far view bake and the COLOR fields of the Tuft material — decode sRGB
    // themselves).
    Color shaded(const Color &color) const {
        const Color linear = srgbToLinear(color);
        return linearToSrgb(Color(linear.r * brightness, linear.g * brightness, linear.b * brightness, color.a));
    }

    bool operator==(const GrassGrain &other) const {
        const auto same = [](const Color &a, const Color &b) { return a.r == b.r && a.g == b.g && a.b == b.b; };
        return same(root, other.root) && same(tip, other.tip) && same(extra, other.extra) &&
               extraShare == other.extraShare && coverage == other.coverage && brightness == other.brightness;
    }
};

struct GrassLayer {
    // Stable identifier: the points of a layer reference it (FloraPoint::layer), so the order of
    // the layers in the list may be changed. Issued by the editor (max + 1), never 0.
    uint32_t id = 0;
    std::string name = "Grass";
    bool enabled = true;
    GrassKind kind = GrassKind::Tuft;
    GrassPlacement placement = GrassPlacement::Procedural;
    uint32_t maskChannel = 0;  // Painted/Combined: channel of the terrain's RGBA mask (0..3)
    float density = 1.f;       // Tuft: fraction of the maximum density (0..1)
    // Mesh: scattering step in meters (the probability at a point is given by the weight of
    // soil/patches/brush — at full weight one plant per spacing²). Points: the least distance
    // between two plants the brush puts.
    float spacing = 0.3f;
    uint32_t soilLayer = 1;    // Procedural: 0 = any ground, 1..4 = weight of a splatmap layer
    float minHeight = -1000.f; // Procedural: relief height filter (terrain local space, m)
    float maxHeight = 1000.f;
    float maxSlopeDeg = 56.6f; // steeper — does not grow
    float noiseCoverage = 1.f; // Procedural: the share of the ground the layer takes, in patches (1 — all of it)
    float scaleMin = 0.35f;    // Tuft: plant height (m); Mesh: size multiplier
    float scaleMax = 0.7f;
    float windInfluence = 1.f; // Tuft: 0 = does not bend, 1 = full response to the scene wind
    float brownian = 1.f;      // Tuft: strength of the chaos of the tuft shape
    // Mesh: the imported mesh as a whole; its origin stands on the ground.
    AssetRef<Asset> mesh; // ImportedMeshAsset
    // Override material: set — the whole mesh uses it; empty — the mesh asset's own slot layout.
    AssetRef<Asset> meshMaterial;
    bool castShadows = false; // Mesh: bushes cast a shadow, grass does not
    GrassGrain grain;         // the far look of the layer; Tuft: the colors of its blades too
};

// Tree kind. The positions are FloraPoints points with a reference to the layer id.
struct TreeLayer {
    // Stable identifier: points reference it (FloraPoint::layer), so the order of the layers
    // in the list may be changed. Issued by the editor (max + 1), never 0.
    uint32_t id = 0;
    std::string name = "Tree";
    bool enabled = true;
    // What a tree of the layer is. A mesh — an imported model as a whole, standing on the bottom
    // of its box. Or a world (it wins when both are named): every mesh the world draws, where it
    // stands under the root, with the root on the ground — and what else of the world works on
    // copies, its colliders and its emitters, at every tree of the layer (TerrainCopies).
    AssetRef<Asset> mesh;         // ImportedMeshAsset
    AssetRef<Asset> meshMaterial; // override of a mesh; empty = the slot layout of the mesh asset
    AssetRef<Asset> world;        // WorldAsset
    // Beyond the tree range (FloraDistances::tree) the tree continues as a billboard with
    // a baked atlas up to the cap of the imposter zone; disabled — it disappears at the range.
    bool imposter = true;
    // Crown density for the occlusion volume (Occlusion Volume): 0 — does not occlude
    // (a boulder); spruce ~0.9, birch ~0.5.
    float canopyDensity = 0.6f;
    // Scale spread of NEW points (brush, scattering); standing trees have their own scale.
    float scaleMin = 0.9f;
    float scaleMax = 1.1f;
};

// Terrain vegetation (a part of .terrain). The wind is the scene wind (SceneWind).
struct FloraSettings {
    std::vector<GrassLayer> grass;
    std::vector<TreeLayer> trees;
};

} // namespace Panda
