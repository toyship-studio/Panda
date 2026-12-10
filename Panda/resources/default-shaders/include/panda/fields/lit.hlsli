// The fields of the lit material, in the order the engine packs them: the template of the lit
// shader (litMaterialData in StaticResources.cpp). The file is the BODY of a block — include it
// inside `cbuffer MATERIAL_FIELDS { ... }`. A template that adds fields of its own puts them after
// this list (panda/fields/veg_crown.hlsli, panda/fields/veg_grass.hlsli), so a field the lit set
// gains reaches every shader that carries the set. The smoke test and the editor compare the
// list with the template (StaticResources::checkTemplateFields).
    float4 baseColorFactor;
    float metallicFactor;
    float roughnessFactor;
    float normalScale;
    float occlusionStrength;
    float4 emissiveFactor;
    uint alphaMode;
    float alphaCutoff;
    uint doubleSided;
    float emissiveIntensity; // HDR: the glow multiplier (may be above 1)
    // Glass (with alphaMode 2): the share of the light that goes through the surface instead of
    // being scattered by it. 0 — an ordinary surface, 1 — clear glass: only its reflections are seen.
    float transmissionFactor;
