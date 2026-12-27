# Tabs and tools

What else the editor part adds, each a list of `EditorExtensions`.

| List | You add |
|---|---|
| `assetKinds` | the icon and the tab of a [file of yours](asset-kinds.md) |
| `assetCreators` | an entry of **New** |
| `viewportTools` | a tool in the world: it takes the left button and draws lines |
| `viewportOverlays` | lines over the world, as the colliders have |
| `documentTypes` | a window of its own |
| `settingsSections` | a form of [settings](settings.md) |
| `statistics` | rows of the Statistics panel |
| `materialPreviews` | how the ball of a material is drawn |
| `iconFolders` | a folder of `editor/resources/`: white PNG icons, named by the file |

```cpp
class RouteEditor final : public AssetEditor {
public:
    explicit RouteEditor(const AssetEditorContext &context)
        : m_asset(context.asset) {}

    void build(PandaUI::View &container) override {
        container.addSubview(makeFormButton("Reverse", PandaUI::ButtonStyle::Neutral, [this] {
            editorHost().assetUndoStack(m_asset).execute(reverseRoute(m_asset)); // a step of undo
        }));
    }

private:
    Panda::AssetId m_asset;
};

extensions.assetKinds.add({"route", "route", PandaUI::Color(0x86A65BFF), createRouteEditor, Dock::Right});
extensions.assetCreators.push_back({"Route", createRouteFile});
```

**`editorHost()`** is the editor as a module sees it:

| | |
|---|---|
| `openAsset`, `revealAsset`, `selectEntity` | go there |
| `pickAsset`, `openFileDialog` | ask the user |
| `assetUndoStack`, `refreshAssetEditors` | edit a file |
| `beginViewportEditing`, `endViewportEditing` | the tool is in hand: a frame around the world, Stop, its own Undo |
| `settings`, `commitSettings`, `openSettings` | the settings |

Every edit is a command on a stack: a `WorldCommand` with `execute` and `undo`. What is missing in the Kit is
added to the Kit.
