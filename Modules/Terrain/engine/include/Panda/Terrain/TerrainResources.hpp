#pragma once

#include "Panda/Assets/MaterialAsset.hpp"
#include "Panda/Extensions/ResourceProviders.hpp"
#include "Panda/Assets/ShaderAsset.hpp"
#include "Panda/Assets/TextureAsset.hpp"

namespace Panda {

namespace Terrain {

    // Static resources of the terrain contribution (ResourceProvider): created after the core
    // (its placeholder textures are needed), the ids are historical core slots reserved in
    // StaticResources (they are persisted in the .mat files of projects).
    namespace Resources {

        // The default of the terrain component (an empty material reference in the component).
        extern AssetRef<ShaderAsset> shader;     // the ground of 4 layers by the splatmap + the far grass
        extern AssetRef<MaterialAsset> material;
        extern AssetRef<ShaderAsset> idsShader;    // IDS pass of the thin terrain vertex
        extern AssetRef<MaterialAsset> idsMaterial;
        extern AssetRef<ShaderAsset> shadowDepthShader; // depth pass of the shadow cascades
        extern Miren::VertexLayoutHandle vertexLayout;  // TerrainVertex
        // Terrain grass (Tuft tufts): a tiling fbm noise (R — wind gusts, G — the color patches
        // of the field, B — spare), the blade shader and the material that carries the fields
        // (the colors come from the grain of each layer).
        extern AssetRef<TextureAsset> noiseTexture;
        extern AssetRef<ShaderAsset> grassShader;
        extern AssetRef<MaterialAsset> grassMaterial;

        ResourceProvider provider();

    } // namespace Resources

} // namespace Terrain

} // namespace Panda
