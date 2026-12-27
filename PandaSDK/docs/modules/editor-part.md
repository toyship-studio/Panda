# A section in the inspector

The editor part stands on `PandaEditorKit` and knows nothing else of the editor.

```cpp
#include <PandaEditorKit/ComponentForm.hpp>
#include <PandaEditorKit/EditorPackageEntry.hpp>
#include <PandaEditorKit/Widgets/Icons.hpp>

using namespace Editor;

void buildBeacon(PandaUI::CollapsibleSection &section, const ComponentInspectorContext &context) {
    ComponentForm<Panda::BeaconComponent> form(context);
    auto data = form.data;     // a copy: the rows change it
    auto commit = form.commit; // writes it to all the selected, as one step of undo

    addNumberRow(section, "Radius", 0.f, 100.f, data->radius, [data, commit](float value) {
        data->radius = value;
        commit();
    }, "radius"); // the name of the field in the file
}

void BeaconsEditor::registerExtensions(EditorExtensions &extensions) {
    ComponentInspector beacon;
    beacon.component = "beaconComponent";
    beacon.displayName = "Beacon";
    beacon.icon = Ic::LightPoint;
    beacon.setPresence = setComponentPresence<Panda::BeaconComponent>;
    beacon.build = buildBeacon;
    extensions.componentInspectors.add(std::move(beacon));
}

PANDA_PACKAGE_EDITOR_ENTRY(BeaconsEditor::registerExtensions)
```

| Row | |
|---|---|
| `addNumberRow`, `addIntegerRow` | a number |
| `addToggleRow`, `addComboRow` | yes or no, one of several |
| `addColorRow`, `addVector3Row` | a color, three numbers |
| `addAssetRow`, `addEntityRow` | a file, an entity |
| `addMainRow` | "the world uses this one" |

- The **last word of a row** is the field in the file. From it the form knows that the selected entities
  differ, and what a placed copy has of its own.
- A form holds nothing: it is built again when the data changes.

More than a component: [Tabs and tools](editor-tools.md).
