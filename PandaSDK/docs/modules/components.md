# A component of a module

A plain struct, and the same struct as the file sees it.

```cpp
struct BeaconComponent final {
    float radius = 2.f;
    AssetRef<Asset> texture;
};

struct BeaconComponentDto : public Rain::Codable {
    float radius = 2.f;
    UUID texture = 0;

    RAIN_FIELDS_BEGIN(BeaconComponentDto)
    RAIN_FIELD(radius)
    RAIN_FIELD(texture)
    RAIN_FIELDS_END
};

void encodeBeacon(Rain::Encoder &encoder, Entity entity) {
    const BeaconComponent &beacon = entity.getComponent<BeaconComponent>();
    BeaconComponentDto dto;
    dto.radius = beacon.radius;
    dto.texture = beacon.texture.getId();
    encoder.encode("beaconComponent", dto);
}

void decodeBeacon(Rain::Decoder &decoder, Entity entity) {
    BeaconComponentDto dto;
    if (!decoder.decode("beaconComponent", dto)) { return; }
    BeaconComponent &beacon = entity.addComponent<BeaconComponent>();
    beacon.radius = dto.radius;
    beacon.texture = AssetRef<Asset>(dto.texture);
}
```

```cpp
extensions.components.add(componentType<BeaconComponent>("beaconComponent", encodeBeacon, decodeBeacon));
```

- `beaconComponent` is its name everywhere: in the files, in the editor, in scripts. It never changes.
- What the simulation computes is not here: it is the state of the [system](world-systems.md).
- One is enough for a world, like a sky? `mainComponentType`, and a field `bool isMain`.
- It names another entity, or has to work on the trees of a terrain? [Copies](component-copies.md).
