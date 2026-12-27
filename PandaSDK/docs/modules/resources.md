# Shaders and materials of a module

What a module makes once and keeps for the whole run.

```cpp
AssetRef<ShaderAsset> shader;
AssetRef<MaterialAsset> material;

void init(AssetHandler &handler) {
    shader = handler.createAsset<ShaderAsset>(
        SHADER_ID, "beacons-shaders/beacon.vert", "beacons-shaders/beacon.frag"
    );
    MaterialData data;
    data.inputs = {MaterialField("baseColorTexture", MaterialFieldType::TEXTURE, AssetRef<Asset>())};
    material = handler.createAsset<MaterialAsset>(MATERIAL_ID, data, shader);
    GameContext::getExtensions().shaderTemplates.add({SHADER_ID, "Beacon", material});
}

void release() {
    shader.reset();
    material.reset();
}
```

```cpp
ResourceProvider provider;
provider.name = "beacons";
provider.init = init;
provider.release = release;
extensions.resourceProviders.add(std::move(provider));
```

- **The shader** is `engine/resources/beacons-shaders/beacon.vert.hlsl` and `.frag.hlsl`.
- **An id** is written into every material made from it: it never changes. Take the next free hundred from
  `0xE0000000`; the particles have `0xE0000100`.
- **`shaderTemplates`** offers it to the materials of a project.
- **`sceneShaders`** is for a shader that takes the light of the scene: every project compiles it for
  what it has switched on.
- **`meshLayouts`** is for vertices of your own: how they are drawn into a shadow and into the picking.
