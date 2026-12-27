# Settings of a module

A struct under its own key in one of two files.

```cpp
struct BeaconSettings final : public Rain::Codable {
    float drawDistance = 200.f;

    RAIN_FIELDS_BEGIN(BeaconSettings)
    RAIN_FIELD(drawDistance)
    RAIN_FIELDS_END
};

extensions.settings.add(settingsType<BeaconSettings>(SettingsScope::Project, "beacons"));
```

```cpp
const float distance = GameContext::getProjectSettings().get<BeaconSettings>().drawDistance;
```

| Scope | File | For |
|---|---|---|
| `Project` | `.Panda/project.json` | what the game is built from; the game gets it too |
| `Editor` | the settings of the user | how one likes the editor; registered by the editor part |

The form, in the editor part:

```cpp
void buildBeaconSettings(CollapsibleSection &section, Panda::TypeContext &store) {
    auto data = std::make_shared<BeaconSettings>(store.get<BeaconSettings>());
    addNumberRow(section, "Draw Distance", 0.f, 1000.f, data->drawDistance, [data](float value) {
        data->drawDistance = value;
        commitSettings<BeaconSettings>(SettingsScope::Project, *data);
    });
}

extensions.settingsSections.push_back({SettingsScope::Project, "BEACONS", buildBeaconSettings});
```

A world has no settings. How it looks is what its entities have: make that a [component](components.md).
