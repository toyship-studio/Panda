#include "Panda/TerrainEditor/TerrainEditorForm.hpp"

#include "Panda/TerrainEditor/TerrainDialogs.hpp"
#include "Panda/TerrainEditor/TerrainDocumentOps.hpp"
#include "Panda/TerrainEditor/TerrainIcons.hpp"

#include <PandaEditorKit/EditorExtensions.hpp>
#include <PandaEditorKit/EditorHost.hpp>
#include <PandaEditorKit/Widgets/FormWidgets.hpp>
#include <PandaEditorKit/Widgets/Icons.hpp>
#include <PandaEditorKit/Widgets/Typography.hpp>

#include <Foundation/Foundation.hpp>
#include <Panda/Assets/WorldAsset.hpp>
#include <Panda/Extensions/Extensions.hpp>
#include <Panda/GameLogic/GameContext.hpp>
#include <Panda/Terrain/TerrainAsset.hpp>

#include <algorithm>
#include <cstdio>
#include <memory>
#include <utility>
#include <vector>

namespace TerrainEditor {

using namespace Editor;
using namespace PandaUI;

namespace {

    // ------------------------------------------------------------------ what the pages share

    // What a page is built from: the terrain of the tab, the host of the form and a copy of the
    // vegetation settings — an edit changes the copy and sends it whole (editFlora puts it into
    // the asset with an undo command).
    struct Form {
        Panda::AssetId id;
        TerrainFormHost host;
        Panda::TerrainAsset *asset = nullptr; // for the build only: a callback takes the asset by its id
        std::shared_ptr<Panda::FloraSettings> flora;
        std::function<void()> emit;
    };

    // The way to a page: the state names it and the form is rebuilt there. A brush that was up
    // does not fit the new page and is put down by that rebuild (bindBrush).
    std::function<void()> go(const TerrainFormHost &host, TerrainPage page, uint32_t layer = 0) {
        return [host, page, layer] {
            host.state->page = page;
            if (page == TerrainPage::GrassLayer) { host.state->grassLayer = layer; }
            if (page == TerrainPage::TreeLayer) { host.state->treeLayer = layer; }
            host.rebuild();
        };
    }

    // The path at the top of a page: the pages above it, then its own name.
    void addPath(
        View &container, const TerrainFormHost &host, std::initializer_list<std::pair<const char *, TerrainPage>> above,
        const std::string &title
    ) {
        std::vector<FormPathStep> steps;
        for (const auto &[name, page] : above) { steps.push_back({name, go(host, page)}); }
        steps.push_back({title, nullptr});
        container.addSubview(makeFormPath(std::move(steps)));
    }

    // A count a person reads at a glance: "28 680".
    std::string formatCount(size_t value) {
        std::string digits = std::to_string(value);
        for (int position = static_cast<int>(digits.size()) - 3; position > 0; position -= 3) {
            digits.insert(static_cast<size_t>(position), " ");
        }
        return digits;
    }

    std::string counted(size_t count, const char *one, const char *many) {
        return formatCount(count) + " " + (count == 1 ? one : many);
    }

    // The points of every layer of a list, by the order of the layers — in a single pass.
    template<typename Layer>
    std::vector<size_t> pointCounts(const Panda::TerrainAsset &asset, Panda::FloraList list, const std::vector<Layer> &layers) {
        std::vector<size_t> counts(layers.size(), 0);
        asset.getPoints(list).forEach([&](const Panda::FloraPoint &point) {
            for (size_t i = 0; i < layers.size(); i++) {
                if (layers[i].id == point.layer) {
                    counts[i]++;
                    break;
                }
            }
        });
        return counts;
    }

    template<typename Layer>
    size_t indexOfLayer(const std::vector<Layer> &layers, uint32_t id) {
        for (size_t i = 0; i < layers.size(); i++) {
            if (layers[i].id == id) { return i; }
        }
        return layers.size();
    }

    template<typename Layer>
    uint32_t nextLayerId(const std::vector<Layer> &layers) {
        uint32_t maxId = 0;
        for (const Layer &layer : layers) { maxId = std::max(maxId, layer.id); }
        return maxId + 1;
    }

    void addSlider(
        CollapsibleSection &section, const char *title, float min, float max, float value,
        std::function<void(float)> apply
    ) {
        auto slider = std::make_shared<Slider>();
        slider->setMinimumValue(min);
        slider->setMaximumValue(max);
        slider->setValue(value);
        slider->setOnValueChanged([apply = std::move(apply)](Slider &s) { apply(s.getValue()); });
        section.addContent(std::make_shared<PropertyRow>(title, slider));
    }

    void addValueRow(CollapsibleSection &section, const char *title, const std::string &value) {
        auto label = std::make_shared<Label>(value);
        label->setFont(Typo::Item);
        label->setTextRole(TextRole::Secondary);
        section.addContent(std::make_shared<PropertyRow>(title, label, false));
    }

    // ------------------------------------------------------------------ the brush of a page

    // The brush is up on the terrain of this tab, with this tool.
    bool brushIs(const Form &form, Panda::TerrainToolKind tool) {
        const Panda::TerrainBrushSettings &brush = form.host.tool->settings();
        return brush.isActive() && Panda::AssetId(brush.assetId) == form.id && brush.tool == tool;
    }

    void takeUpBrush(const TerrainFormHost &host, Panda::AssetId id, Panda::TerrainToolKind tool) {
        Panda::TerrainBrushSettings &brush = host.tool->settings();
        const Panda::AssetId previous(brush.isActive() ? brush.assetId : 0u);
        brush.assetId = static_cast<uint32_t>(id);
        brush.tool = tool;
        host.tool->settingsChanged();
        // One brush for the editor: the form of the terrain it was taken from shows it down.
        if (previous != Panda::AssetId(0) && previous != id) { editorHost().refreshAssetEditors(previous); }
    }

    void putDownBrush(const TerrainFormHost &host, Panda::AssetId id) {
        Panda::TerrainBrushSettings &brush = host.tool->settings();
        if (Panda::AssetId(brush.assetId) != id) { return; } // the brush of another terrain is not this form's
        brush.tool = Panda::TerrainToolKind::None;
        brush.assetId = 0;
        host.tool->settingsChanged();
    }

    // The section of a brush. Its first row takes the brush up and puts it down: while "Use in
    // Scene" is on, the left button over the terrain in the Scene is the brush. `aim` names what
    // the brush edits (the layer of the page) as it is taken up. The rows under it are there
    // whether the brush is up or not: what it will do is chosen before it is used.
    std::shared_ptr<CollapsibleSection> makeBrushSection(
        const Form &form, Panda::TerrainToolKind tool, std::function<void(Panda::TerrainBrushSettings &)> aim = nullptr
    ) {
        auto section = makeFormSection("BRUSH");
        const TerrainFormHost host = form.host;
        const Panda::AssetId id = form.id;
        addToggleRow(*section, "Use in Scene", brushIs(form, tool), [host, id, tool, aim = std::move(aim)](bool on) {
            if (!on) {
                putDownBrush(host, id);
                return;
            }
            if (aim) { aim(host.tool->settings()); }
            takeUpBrush(host, id, tool);
        })->setHelp("The left button in the Scene is the brush");
        return section;
    }

    // A choice between the few modes of a brush, all of them in sight. The segments are narrow:
    // the form of a terrain stands in a side dock.
    void addBrushModes(
        CollapsibleSection &section, const char *title, std::initializer_list<const char *> modes, int selected,
        std::function<void(int)> choose
    ) {
        auto control = std::make_shared<SegmentedControl>();
        SegmentedControlAppearance appearance = control->appearance();
        appearance.segmentPaddingX = 4.f;
        appearance.minSegmentWidth = 20.f;
        control->setAppearance(appearance);
        control->setSegments(std::vector<std::string>(modes.begin(), modes.end()));
        control->setSelectedSegmentIndex(selected);
        control->setOnSelectionChanged([choose = std::move(choose)](SegmentedControl &c) {
            if (c.selectedSegmentIndex() >= 0) { choose(c.selectedSegmentIndex()); }
        });
        section.addContent(std::make_shared<PropertyRow>(title, control));
    }

    void addBrushRadius(CollapsibleSection &section, const TerrainFormHost &host) {
        Panda::TerrainTool *tool = host.tool;
        addSlider(section, "Radius", 1.f, 50.f, tool->settings().radius, [tool](float value) {
            tool->settings().radius = value;
            tool->settingsChanged();
        });
    }

    // The brush stays with the page it was taken up on. Whatever takes the form elsewhere — a row,
    // the path, an undo that removes the layer of the page, a placement that needs no brush any
    // more — ends in a rebuild, and the rebuild puts down a brush that does not fit its page.
    void bindBrush(const Form &form) {
        const TerrainEditorState &state = *form.host.state;
        const Panda::TerrainBrushSettings &brush = form.host.tool->settings();
        if (!brush.isActive() || Panda::AssetId(brush.assetId) != form.id) { return; }
        bool fits = false;
        switch (brush.tool) {
            case Panda::TerrainToolKind::None: break;
            case Panda::TerrainToolKind::Sculpt: fits = state.page == TerrainPage::Relief; break;
            case Panda::TerrainToolKind::Paint: fits = state.page == TerrainPage::Ground; break;
            case Panda::TerrainToolKind::Grass: {
                const size_t i = indexOfLayer(form.flora->grass, state.grassLayer);
                fits = state.page == TerrainPage::GrassLayer && brush.grassLayer == state.grassLayer &&
                       i < form.flora->grass.size() && form.flora->grass[i].placement != Panda::GrassPlacement::Procedural;
                break;
            }
            case Panda::TerrainToolKind::Trees:
                fits = state.page == TerrainPage::TreeLayer && brush.treeLayer == state.treeLayer;
                break;
        }
        if (!fits) { putDownBrush(form.host, form.id); }
    }

    // ------------------------------------------------------------------ the first page

    void buildRootPage(View &container, const Form &form) {
        const Panda::TerrainData &data = form.asset->getData();
        char relief[96];
        std::snprintf(relief, sizeof(relief), "%g × %g m", data.cellsX * data.cellSize, data.cellsZ * data.cellSize);
        container.addSubview(std::make_shared<FormPageRow>(Ic::Terrain, "Relief", relief, go(form.host, TerrainPage::Relief)));
        container.addSubview(std::make_shared<FormPageRow>(
            Ic::Ground, "Ground", counted(Panda::TerrainData::LAYER_COUNT, "layer", "layers"), go(form.host, TerrainPage::Ground)
        ));
        const Panda::FloraSettings &flora = *form.flora;
        container.addSubview(std::make_shared<FormPageRow>(
            Ic::FloraTuft, "Grass & Bushes", flora.grass.empty() ? "No layers" : counted(flora.grass.size(), "layer", "layers"),
            go(form.host, TerrainPage::Grass)
        ));
        const size_t trees = form.asset->getPoints(Panda::FloraList::Trees).count();
        container.addSubview(std::make_shared<FormPageRow>(
            Ic::FloraTree, "Trees",
            flora.trees.empty() ? "No layers" : counted(flora.trees.size(), "layer", "layers") + " · " + counted(trees, "tree", "trees"),
            go(form.host, TerrainPage::Trees)
        ));
    }

    // ------------------------------------------------------------------ Relief

    void buildReliefPage(View &container, const Form &form) {
        addPath(container, form.host, {{"Terrain", TerrainPage::Root}}, "Relief");
        const TerrainFormHost host = form.host;
        const Panda::AssetId id = form.id;
        const Panda::TerrainData &data = form.asset->getData();
        const uint32_t cellsX = data.cellsX;
        const uint32_t cellsZ = data.cellsZ;
        const float cellSize = data.cellSize;

        auto grid = makeFormSection("GRID");
        char text[96];
        std::snprintf(text, sizeof(text), "%g × %g m", cellsX * cellSize, cellsZ * cellSize);
        addValueRow(*grid, "Size", text);
        std::snprintf(text, sizeof(text), "%u × %u", cellsX, cellsZ);
        addValueRow(*grid, "Cells", text);
        std::snprintf(text, sizeof(text), "%g m", cellSize);
        addValueRow(*grid, "Cell", text);
        auto resize = makeFormButton("Resize…", ButtonStyle::Neutral, nullptr);
        resize->setOnClick([host, id, cellsX, cellsZ, cellSize](Button &button) {
            showResizeTerrainDialog(button.getContext(), cellsX, cellsZ, cellSize, [host, id](uint32_t x, uint32_t z) {
                resizeTerrain(host, id, x, z);
            });
        });
        auto import = makeFormButton("Import Heightmap…", ButtonStyle::Neutral, nullptr);
        import->setOnClick([host, id](Button &button) {
            showImportHeightmapDialog(button.getContext(), [host, id](const std::string &path, float heightScale) {
                importHeightmap(host, id, path, heightScale);
            });
        });
        grid->addContent(makeFormButtonRow({resize}));
        grid->addContent(makeFormButtonRow({import}));
        container.addSubview(grid);

        auto section = makeBrushSection(form, Panda::TerrainToolKind::Sculpt);
        Panda::TerrainTool *tool = host.tool;
        const Panda::TerrainBrushSettings &brush = tool->settings();
        int mode = 0;
        switch (brush.sculptMode) {
            case Panda::TerrainBrushMode::Flatten: mode = 2; break;
            case Panda::TerrainBrushMode::Smooth: mode = 3; break;
            default: mode = brush.subtract ? 1 : 0; break;
        }
        addComboRow(*section, "Mode", {"Raise", "Lower", "Flatten", "Smooth"}, mode, [tool](int chosen) {
            Panda::TerrainBrushSettings &settings = tool->settings();
            settings.sculptMode = chosen == 2 ? Panda::TerrainBrushMode::Flatten
                                  : chosen == 3 ? Panda::TerrainBrushMode::Smooth : Panda::TerrainBrushMode::Raise;
            settings.subtract = chosen == 1;
            tool->settingsChanged();
        });
        addBrushRadius(*section, host);
        addSlider(*section, "Strength", 0.5f, 20.f, brush.strength, [tool](float value) {
            tool->settings().strength = value;
            tool->settingsChanged();
        });
        container.addSubview(section);
    }

    // ------------------------------------------------------------------ Ground

    void buildGroundPage(View &container, const Form &form) {
        addPath(container, form.host, {{"Terrain", TerrainPage::Root}}, "Ground");
        const TerrainFormHost host = form.host;
        auto section = makeBrushSection(form, Panda::TerrainToolKind::Paint);
        Panda::TerrainTool *tool = host.tool;
        const Panda::TerrainBrushSettings &brush = tool->settings();
        // No names of meaning: the layers are numbered as the material of the terrain numbers them.
        addBrushModes(
            *section, "Layer", {"1", "2", "3", "4"},
            std::clamp(brush.paintLayer, 1, static_cast<int>(Panda::TerrainData::LAYER_COUNT)) - 1, [tool](int chosen) {
                tool->settings().paintLayer = chosen + 1;
                tool->settingsChanged();
            }
        );
        addBrushRadius(*section, host);
        addSlider(*section, "Strength", 0.5f, 20.f, brush.paintStrength, [tool](float value) {
            tool->settings().paintStrength = value;
            tool->settingsChanged();
        });
        section->addContent(makeFormHint("The layers of the material of the terrain, by their numbers."));
        container.addSubview(section);
    }

    // ------------------------------------------------------------------ Grass & Bushes

    const char *grassIcon(const Panda::GrassLayer &layer) {
        return layer.kind == Panda::GrassKind::Tuft ? Ic::FloraTuft : Ic::FloraGrassMesh;
    }

    // A layer whose placement reads a channel of the painted mask.
    bool usesMask(Panda::GrassPlacement placement) {
        return placement == Panda::GrassPlacement::Painted || placement == Panda::GrassPlacement::Combined;
    }

    // The first channel of the painted mask not occupied by other painted layers; -1 — all occupied.
    int freeMaskChannel(const Panda::FloraSettings &flora, size_t except) {
        uint32_t used = 0;
        for (size_t i = 0; i < flora.grass.size(); i++) {
            if (i != except && usesMask(flora.grass[i].placement)) { used |= 1u << flora.grass[i].maskChannel; }
        }
        for (uint32_t channel = 0; channel < Panda::TerrainData::FLORA_MASK_CHANNELS; channel++) {
            if (!(used & (1u << channel))) { return static_cast<int>(channel); }
        }
        return -1;
    }

    std::string grassCaption(const Panda::GrassLayer &layer, size_t points) {
        static const char *placements[] = {"by rules", "painted", "by rules + brush", "by points"};
        const char *kind = layer.kind == Panda::GrassKind::Tuft ? "Tuft" : "Mesh";
        std::string caption =
            std::string(kind) + " · " + placements[std::min<uint32_t>(static_cast<uint32_t>(layer.placement), 3u)];
        if (layer.placement == Panda::GrassPlacement::Points) { caption += " · " + counted(points, "plant", "plants"); }
        return caption;
    }

    // The switch of a layer that is drawn or not, in its row of the list.
    template<typename Layers>
    std::shared_ptr<Switch>
    makeLayerSwitch(const Form &form, Layers Panda::FloraSettings::*list, size_t index, bool enabled) {
        auto toggle = std::make_shared<Switch>();
        toggle->setOn(enabled);
        toggle->setTooltip("Draw the layer");
        toggle->setOnValueChanged(
            [flora = form.flora, emit = form.emit, rebuild = form.host.rebuild, list, index](Switch &t) {
                ((*flora).*list)[index].enabled = t.isOn();
                emit();
                rebuild();
            }
        );
        return toggle;
    }

    void buildGrassPage(View &container, const Form &form) {
        addPath(container, form.host, {{"Terrain", TerrainPage::Root}}, "Grass & Bushes");
        const Panda::FloraSettings &flora = *form.flora;
        const std::vector<size_t> counts = pointCounts(*form.asset, Panda::FloraList::Grass, flora.grass);
        for (size_t i = 0; i < flora.grass.size(); i++) {
            const Panda::GrassLayer &layer = flora.grass[i];
            auto row = std::make_shared<FormPageRow>(
                grassIcon(layer), layer.name, grassCaption(layer, counts[i]), go(form.host, TerrainPage::GrassLayer, layer.id)
            );
            row->setAccessory(makeLayerSwitch(form, &Panda::FloraSettings::grass, i, layer.enabled));
            row->setDimmed(!layer.enabled);
            container.addSubview(row);
        }
        if (flora.grass.empty()) {
            container.addSubview(makeFormHint(
                "No layers. A layer of grass or bushes grows by rules, where it is painted, or plant by plant."
            ));
        }
        auto add = makeFormButton("Add Layer…", ButtonStyle::AccentOutline, nullptr);
        add->setOnClick([flora = form.flora, emit = form.emit, host = form.host](Button &button) {
            showAddGrassLayerDialog(button.getContext(), [flora, emit, host](Panda::GrassLayer layer) {
                layer.id = nextLayerId(flora->grass);
                const uint32_t id = layer.id;
                flora->grass.push_back(std::move(layer));
                emit();
                go(host, TerrainPage::GrassLayer, id)(); // a new layer is there to be set up
            });
        });
        container.addSubview(makeFormButtonRow({add}));
    }

    void buildGrassLayerPage(View &container, const Form &form, size_t i) {
        const Panda::GrassLayer &layer = form.flora->grass[i];
        addPath(
            container, form.host, {{"Terrain", TerrainPage::Root}, {"Grass & Bushes", TerrainPage::Grass}},
            layer.name.empty() ? "Layer" : layer.name
        );
        const TerrainFormHost host = form.host;
        const Panda::AssetId id = form.id;
        const std::shared_ptr<Panda::FloraSettings> flora = form.flora;
        const std::function<void()> emit = form.emit;
        const uint32_t layerId = layer.id;
        // An edit of a field goes into layer i of the copy of the settings.
        const auto number = [&](CollapsibleSection &section, const char *title, float min, float max, float value,
                                void (*apply)(Panda::GrassLayer &, float)) {
            return addNumberRow(section, title, min, max, value, [flora, emit, i, apply](float v) {
                apply(flora->grass[i], v);
                emit();
            });
        };
        const bool meshKind = layer.kind == Panda::GrassKind::Mesh;
        const bool painted = layer.placement == Panda::GrassPlacement::Painted;
        const bool points = layer.placement == Panda::GrassPlacement::Points;

        // ---- What grows.
        auto what = makeFormSection("LAYER");
        auto nameField = std::make_shared<TextField>();
        nameField->setText(layer.name);
        nameField->setOnSubmit([flora, emit, i, rebuild = host.rebuild](TextField &f) {
            flora->grass[i].name = f.getText();
            emit();
            rebuild(); // the path of the page says the name
        });
        what->addContent(std::make_shared<PropertyRow>("Name", nameField));
        if (meshKind) {
            // The imported mesh as a whole + a material (empty = the materials of its primitives).
            addAssetRow(*what, "Mesh", "mesh", static_cast<uint32_t>(layer.mesh.getId()), [flora, emit, i](uint32_t asset) {
                flora->grass[i].mesh = assetRefOf(asset);
                emit();
            });
            addAssetRow(*what, "Material Override", "material", static_cast<uint32_t>(layer.meshMaterial.getId()),
                [flora, emit, i](uint32_t asset) {
                    flora->grass[i].meshMaterial = assetRefOf(asset);
                    emit();
                }
            );
        }
        number(*what, "Scale Min", 0.05f, 3.f, layer.scaleMin, [](Panda::GrassLayer &l, float v) { l.scaleMin = v; });
        number(*what, "Scale Max", 0.05f, 3.f, layer.scaleMax, [](Panda::GrassLayer &l, float v) { l.scaleMax = v; });
        if (meshKind) {
            addToggleRow(*what, "Cast Shadows", layer.castShadows, [flora, emit, i](bool on) {
                flora->grass[i].castShadows = on;
                emit();
            });
        } else {
            number(*what, "Wind Influence", 0.f, 1.f, layer.windInfluence, [](Panda::GrassLayer &l, float v) { l.windInfluence = v; });
            number(*what, "Brownian", 0.f, 3.f, layer.brownian, [](Panda::GrassLayer &l, float v) { l.brownian = v; });
        }
        container.addSubview(what);

        // ---- Where it grows: rules, the brush, rules with the brush on top, or points. The mask
        // channel is assigned automatically — the first free one; on a change between the modes
        // that read it the channel is re-encoded (what has been painted is preserved). The points
        // of a layer stay with it whatever its placement is.
        auto where = makeFormSection("PLACEMENT");
        addComboRow(
            *where, "Placement", {"By Rules", "Painted", "By Rules + Brush", "By Points"},
            std::min(static_cast<int>(layer.placement), 3),
            [flora, emit, i, host, id](int selected) {
                Panda::GrassLayer &edited = flora->grass[i];
                const Panda::GrassPlacement from = edited.placement;
                const auto to = static_cast<Panda::GrassPlacement>(selected);
                if (to == from) { return; }
                if (usesMask(to) && !usesMask(from)) {
                    const int channel = freeMaskChannel(*flora, i);
                    if (channel < 0) { // every channel of the mask is taken: the layer stays as it was
                        LOG_WARN_EDITOR(
                            "A terrain paints %u layers of grass: give another painted layer a placement without the brush first.",
                            Panda::TerrainData::FLORA_MASK_CHANNELS
                        );
                        host.rebuild();
                        return;
                    }
                    edited.maskChannel = static_cast<uint32_t>(channel);
                }
                edited.placement = to;
                emit();
                if (usesMask(to)) {
                    // A channel entered from a mode that does not read it is a clean one.
                    const Panda::GrassPlacement read = usesMask(from) ? from : Panda::GrassPlacement::Procedural;
                    convertFloraMask(host, id, edited.maskChannel, static_cast<uint32_t>(read), static_cast<uint32_t>(to));
                }
                host.rebuild(); // the rows of the layer depend on the placement
            }
        );
        if (meshKind || points) {
            number(
                *where, points ? "Brush Spacing (m)" : "Spacing (m)", points ? 0.05f : 0.2f, 200.f, layer.spacing,
                [](Panda::GrassLayer &l, float v) { l.spacing = v; }
            );
        } else {
            number(*where, "Density", 0.f, 1.f, layer.density, [](Panda::GrassLayer &l, float v) { l.density = v; });
        }
        if (!painted && !points) { // the brush and the points are a direct intent: soil, height and patches do not filter
            addComboRow(
                *where, "Ground Layer", {"Any", "1", "2", "3", "4"}, static_cast<int>(std::min(layer.soilLayer, 4u)),
                [flora, emit, i](int selected) {
                    flora->grass[i].soilLayer = static_cast<uint32_t>(std::max(selected, 0));
                    emit();
                }
            );
            number(*where, "Min Height", -1000.f, 1000.f, layer.minHeight, [](Panda::GrassLayer &l, float v) { l.minHeight = v; });
            number(*where, "Max Height", -1000.f, 1000.f, layer.maxHeight, [](Panda::GrassLayer &l, float v) { l.maxHeight = v; });
            number(*where, "Noise Coverage", 0.f, 1.f, layer.noiseCoverage, [](Panda::GrassLayer &l, float v) { l.noiseCoverage = v; })
                ->setHelp("The share of the ground the layer takes, in patches");
        }
        if (!points) {
            number(*where, "Max Slope", 0.f, 90.f, layer.maxSlopeDeg, [](Panda::GrassLayer &l, float v) { l.maxSlopeDeg = v; });
        }
        // The plants of a layer placed by points: how many there are, and all of them away.
        const size_t plants = pointCounts(*form.asset, Panda::FloraList::Grass, form.flora->grass)[i];
        if (points || plants > 0) {
            addValueRow(*where, "Plants", formatCount(plants));
            if (plants > 0) {
                where->addContent(makeFormButtonRow({makeFormButton("Clear Plants", ButtonStyle::Neutral, [host, id, layerId] {
                    clearPoints(host, id, Panda::FloraList::Grass, layerId);
                })}));
            }
        }
        container.addSubview(where);

        // ---- The brush of the layer: its painted mask, or its plants.
        if (layer.placement != Panda::GrassPlacement::Procedural) {
            auto section = makeBrushSection(form, Panda::TerrainToolKind::Grass, [layerId](Panda::TerrainBrushSettings &settings) {
                settings.grassLayer = layerId;
            });
            Panda::TerrainTool *tool = host.tool;
            const Panda::TerrainBrushSettings &brush = tool->settings();
            addBrushModes(*section, "Mode", {points ? "Plant" : "Paint", "Erase"}, brush.grassErase ? 1 : 0, [tool](int chosen) {
                tool->settings().grassErase = chosen == 1;
                tool->settingsChanged();
            });
            addBrushRadius(*section, host);
            addSlider(*section, "Strength", 0.2f, 8.f, brush.grassStrength, [tool](float value) {
                tool->settings().grassStrength = value;
                tool->settingsChanged();
            });
            container.addSubview(section);
        }

        // ---- The colors: of the blades of a Tuft layer, and of the ground where the layer grows
        // past the distance its plants are drawn to.
        auto look = makeFormSection(meshKind ? "FAR LOOK" : "COLORS");
        const Panda::GrassGrain &grain = layer.grain;
        const auto color = [&](const char *title, const Panda::Color &value, void (*apply)(Panda::GrassGrain &, const Panda::Color &)) {
            addColorRow(*look, title, value, [flora, emit, i, apply](const Panda::Color &c) {
                apply(flora->grass[i].grain, c);
                emit();
            });
        };
        color("Root", grain.root, [](Panda::GrassGrain &g, const Panda::Color &c) { g.root = c; });
        color("Tip", grain.tip, [](Panda::GrassGrain &g, const Panda::Color &c) { g.tip = c; });
        color("Extra", grain.extra, [](Panda::GrassGrain &g, const Panda::Color &c) { g.extra = c; });
        number(*look, "Extra Share", 0.f, 1.f, grain.extraShare, [](Panda::GrassLayer &l, float v) { l.grain.extraShare = v; });
        number(*look, "Far Coverage", 0.f, 1.f, grain.coverage, [](Panda::GrassLayer &l, float v) { l.grain.coverage = v; })
            ->setHelp("How much of the ground the layer covers from afar");
        number(*look, "Brightness", 0.f, 1.f, grain.brightness, [](Panda::GrassLayer &l, float v) { l.grain.brightness = v; });
        look->addContent(makeFormHint(
            meshKind ? "The ground where the layer grows, past the distance its meshes are drawn to."
                     : "The blades, and the ground where they grow past the distance they are drawn to."
        ));
        container.addSubview(look);

        auto remove = makeFormButton("Delete Layer", ButtonStyle::Neutral, [flora, emit, i, host] {
            // The plants of the layer are taken along by editFlora — in one undo command with it.
            flora->grass.erase(flora->grass.begin() + static_cast<std::ptrdiff_t>(i));
            emit();
            go(host, TerrainPage::Grass)();
        });
        container.addSubview(makeFormButtonRow({remove}));
    }

    // ------------------------------------------------------------------ Trees

    void buildTreesPage(View &container, const Form &form) {
        addPath(container, form.host, {{"Terrain", TerrainPage::Root}}, "Trees");
        const Panda::FloraSettings &flora = *form.flora;
        const std::vector<size_t> counts = pointCounts(*form.asset, Panda::FloraList::Trees, flora.trees);
        for (size_t i = 0; i < flora.trees.size(); i++) {
            const Panda::TreeLayer &layer = flora.trees[i];
            auto row = std::make_shared<FormPageRow>(
                layer.canopyDensity > 0.f ? Ic::FloraTree : Ic::FloraRock, layer.name, counted(counts[i], "tree", "trees"),
                go(form.host, TerrainPage::TreeLayer, layer.id)
            );
            row->setAccessory(makeLayerSwitch(form, &Panda::FloraSettings::trees, i, layer.enabled));
            row->setDimmed(!layer.enabled);
            container.addSubview(row);
        }
        if (flora.trees.empty()) {
            container.addSubview(makeFormHint("No layers. The trees of a layer stand where its brush or Scatter put them."));
        }
        auto add = makeFormButton("Add Layer…", ButtonStyle::AccentOutline, nullptr);
        add->setOnClick([flora = form.flora, emit = form.emit, host = form.host](Button &button) {
            showAddTreeLayerDialog(button.getContext(), [flora, emit, host](Panda::TreeLayer layer) {
                layer.id = nextLayerId(flora->trees);
                const uint32_t id = layer.id;
                flora->trees.push_back(std::move(layer));
                emit();
                go(host, TerrainPage::TreeLayer, id)(); // a new layer is there to be set up
            });
        });
        container.addSubview(makeFormButtonRow({add}));
    }

    // What of a tree world its trees do not have — its lights, its scripts, its sounds: the kinds
    // of components that do not work on copies, as the inspector names them.
    std::string leftOutOfTrees(const Panda::AssetRef<Panda::Asset> &world) {
        Panda::WorldAsset *placed = world.as<Panda::WorldAsset>().get();
        if (placed == nullptr) { return {}; }
        Panda::Entity root = placed->root();
        if (!root.isValid()) { return {}; }
        std::string names;
        for (const std::string &key : Panda::GameContext::getExtensions().components.leftOutOfCopies(root)) {
            std::string name;
            if (const ComponentInspector *inspector = editorExtensions().componentInspectors.find(key)) {
                name = inspector->displayName;
            } else if (key == "scriptListComponent") {
                name = "Scripts";
            } else {
                const std::string suffix = "Component";
                const bool named = key.size() > suffix.size() && key.compare(key.size() - suffix.size(), suffix.size(), suffix) == 0;
                name = humanizeIdentifier(named ? key.substr(0, key.size() - suffix.size()) : key);
            }
            names += (names.empty() ? "" : ", ") + name;
        }
        return names;
    }

    void buildTreeLayerPage(View &container, const Form &form, size_t i) {
        const Panda::TreeLayer &layer = form.flora->trees[i];
        addPath(
            container, form.host, {{"Terrain", TerrainPage::Root}, {"Trees", TerrainPage::Trees}},
            layer.name.empty() ? "Layer" : layer.name
        );
        const TerrainFormHost host = form.host;
        const Panda::AssetId id = form.id;
        const std::shared_ptr<Panda::FloraSettings> flora = form.flora;
        const std::function<void()> emit = form.emit;
        const uint32_t layerId = layer.id;
        const auto number = [&](CollapsibleSection &section, const char *title, float min, float max, float value,
                                void (*apply)(Panda::TreeLayer &, float)) {
            return addNumberRow(section, title, min, max, value, [flora, emit, i, apply](float v) {
                apply(flora->trees[i], v);
                emit();
            });
        };

        // ---- What a tree is: a world — its meshes where they stand under its root, and what
        // else of it works on copies (its colliders, its emitters) — or one imported mesh.
        auto what = makeFormSection("LAYER");
        auto nameField = std::make_shared<TextField>();
        nameField->setText(layer.name);
        nameField->setOnSubmit([flora, emit, i, rebuild = host.rebuild](TextField &f) {
            flora->trees[i].name = f.getText();
            emit();
            rebuild(); // the path of the page says the name
        });
        what->addContent(std::make_shared<PropertyRow>("Name", nameField));
        addAssetRow(*what, "World", "world", static_cast<uint32_t>(layer.world.getId()),
            [flora, emit, i, rebuild = host.rebuild](uint32_t asset) {
                flora->trees[i].world = assetRefOf(asset);
                emit();
                rebuild(); // a world leaves no place for a mesh
            }
        )->setHelp("Its meshes, colliders and emitters");
        if (layer.world.getId() != 0) {
            const std::string leftOut = leftOutOfTrees(layer.world);
            if (!leftOut.empty()) { what->addContent(makeFormWarning("Not on the trees: " + leftOut + ".")); }
        } else {
            addAssetRow(*what, "Mesh", "mesh", static_cast<uint32_t>(layer.mesh.getId()), [flora, emit, i](uint32_t asset) {
                flora->trees[i].mesh = assetRefOf(asset);
                emit();
            });
            addAssetRow(*what, "Material Override", "material", static_cast<uint32_t>(layer.meshMaterial.getId()),
                [flora, emit, i](uint32_t asset) {
                    flora->trees[i].meshMaterial = assetRefOf(asset);
                    emit();
                }
            );
        }
        addToggleRow(*what, "Imposter", layer.imposter, [flora, emit, i](bool on) {
            flora->trees[i].imposter = on;
            emit();
        })->setHelp("A billboard past the Tree Distance of the project");
        number(*what, "Canopy Density", 0.f, 1.f, layer.canopyDensity, [](Panda::TreeLayer &l, float v) { l.canopyDensity = v; })
            ->setHelp("How much of the sky a crown hides; 0 — none");
        // The spread of the size of new trees (the brush, Scatter); the trees that stand do not change.
        number(*what, "Scale Min", 0.05f, 5.f, layer.scaleMin, [](Panda::TreeLayer &l, float v) { l.scaleMin = v; });
        number(*what, "Scale Max", 0.05f, 5.f, layer.scaleMax, [](Panda::TreeLayer &l, float v) { l.scaleMax = v; });
        container.addSubview(what);

        // ---- The trees of the layer: how many stand, many at once by rules, all of them away.
        auto trees = makeFormSection("TREES");
        const size_t count = pointCounts(*form.asset, Panda::FloraList::Trees, form.flora->trees)[i];
        addValueRow(*trees, "Standing", formatCount(count));
        const std::string layerName = layer.name;
        auto scatter = makeFormButton("Scatter…", ButtonStyle::Neutral, nullptr);
        scatter->setOnClick([host, id, layerId, layerName](Button &button) {
            showScatterTreesDialog(
                button.getContext(), layerName,
                [host, id, layerId](const Panda::TreeScatterRules &rules, bool replaceExisting) {
                    scatterTrees(host, id, layerId, rules, replaceExisting);
                }
            );
        });
        auto clear = makeFormButton("Clear Trees", ButtonStyle::Neutral, [host, id, layerId] {
            clearPoints(host, id, Panda::FloraList::Trees, layerId);
        });
        clear->setEnabled(count > 0);
        trees->addContent(makeFormButtonRow({scatter, clear}));
        container.addSubview(trees);

        // ---- The brush of the layer: a tree at a time.
        auto section = makeBrushSection(form, Panda::TerrainToolKind::Trees, [layerId](Panda::TerrainBrushSettings &settings) {
            settings.treeLayer = layerId;
        });
        Panda::TerrainTool *tool = host.tool;
        const Panda::TerrainBrushSettings &brush = tool->settings();
        addBrushModes(*section, "Mode", {"Plant", "Erase"}, brush.treeErase ? 1 : 0, [tool, rebuild = host.rebuild](int chosen) {
            tool->settings().treeErase = chosen == 1;
            tool->settingsChanged();
            rebuild(); // planting and erasing have rows of their own
        });
        addBrushRadius(*section, host);
        if (!brush.treeErase) {
            addSlider(*section, "Spacing (m)", 1.f, 40.f, brush.treeSpacing, [tool](float value) {
                tool->settings().treeSpacing = value;
                tool->settingsChanged();
            });
            addSlider(*section, "Rate (1/s)", 1.f, 60.f, brush.treeRate, [tool](float value) {
                tool->settings().treeRate = value;
                tool->settingsChanged();
            });
        } else {
            addToggleRow(*section, "All Layers", brush.treeEraseAll, [tool](bool on) {
                tool->settings().treeEraseAll = on;
                tool->settingsChanged();
            })->setHelp("Erase the trees of every layer");
        }
        container.addSubview(section);

        auto remove = makeFormButton("Delete Layer", ButtonStyle::Neutral, [flora, emit, i, host] {
            // The trees of the layer are taken along by editFlora — in one undo command with it.
            flora->trees.erase(flora->trees.begin() + static_cast<std::ptrdiff_t>(i));
            emit();
            go(host, TerrainPage::Trees)();
        });
        container.addSubview(makeFormButtonRow({remove}));
    }

    // The page of the state, when its layer is still there: a layer that is gone (deleted, an
    // undo of its making) leaves the form at the list it was in.
    void settlePage(TerrainEditorState &state, const Panda::FloraSettings &flora) {
        if (state.page == TerrainPage::GrassLayer && indexOfLayer(flora.grass, state.grassLayer) == flora.grass.size()) {
            state.page = TerrainPage::Grass;
        }
        if (state.page == TerrainPage::TreeLayer && indexOfLayer(flora.trees, state.treeLayer) == flora.trees.size()) {
            state.page = TerrainPage::Trees;
        }
    }

} // namespace

void buildTerrainEditor(View &container, Panda::AssetId id, const TerrainFormHost &host) {
    Panda::AssetRef<Panda::TerrainAsset> asset{id};
    if (!asset.isValid() || !asset->getData().isValid()) { return; }
    TerrainEditorState &state = *host.state;
    if (state.assetId != id) { state = TerrainEditorState{id}; }

    Form form;
    form.id = id;
    form.host = host;
    form.asset = asset.get();
    form.flora = std::make_shared<Panda::FloraSettings>(asset->getFloraSettings());
    form.emit = [host, id, data = form.flora] { editFlora(host, id, *data); };
    settlePage(state, *form.flora);
    bindBrush(form);

    switch (state.page) {
        case TerrainPage::Root: buildRootPage(container, form); break;
        case TerrainPage::Relief: buildReliefPage(container, form); break;
        case TerrainPage::Ground: buildGroundPage(container, form); break;
        case TerrainPage::Grass: buildGrassPage(container, form); break;
        case TerrainPage::GrassLayer:
            buildGrassLayerPage(container, form, indexOfLayer(form.flora->grass, state.grassLayer));
            break;
        case TerrainPage::Trees: buildTreesPage(container, form); break;
        case TerrainPage::TreeLayer:
            buildTreeLayerPage(container, form, indexOfLayer(form.flora->trees, state.treeLayer));
            break;
    }
}

TerrainAssetEditor::TerrainAssetEditor(const Editor::AssetEditorContext &context)
    : m_context(context) {}

void TerrainAssetEditor::build(View &container) {
    TerrainFormHost host;
    host.tool = &terrainTool();
    host.state = &m_state;
    host.rebuild = m_context.rebuild;
    buildTerrainEditor(container, m_context.asset, host);
}

std::string TerrainAssetEditor::page() const {
    switch (m_state.page) {
        case TerrainPage::Root: return "terrain";
        case TerrainPage::Relief: return "relief";
        case TerrainPage::Ground: return "ground";
        case TerrainPage::Grass: return "grass";
        case TerrainPage::GrassLayer: return "grass/" + std::to_string(m_state.grassLayer);
        case TerrainPage::Trees: return "trees";
        case TerrainPage::TreeLayer: return "trees/" + std::to_string(m_state.treeLayer);
    }
    return {};
}

} // namespace TerrainEditor
