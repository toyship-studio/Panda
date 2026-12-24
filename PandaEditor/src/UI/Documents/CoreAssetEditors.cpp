#include "UI/Documents/CoreAssetEditors.hpp"

#include "Preview/AssetPreviews.hpp"
#include "Project/Loader/AssetHandlerEditor.hpp"
#include "UI/EditorModelHelper.hpp"

#include <PandaEditorKit/EditorExtensions.hpp>
#include <PandaEditorKit/EditorHost.hpp>
#include <PandaEditorKit/Widgets/AssetWell.hpp>
#include <PandaEditorKit/Widgets/FormWidgets.hpp>
#include <PandaEditorKit/Widgets/Icons.hpp>
#include <PandaEditorKit/Widgets/Typography.hpp>

#include <Panda/Assets/BuiltinAssets.hpp>
#include <Panda/Assets/MaterialAsset.hpp>
#include <Panda/Assets/MaterialSystemValues.hpp>
#include <Panda/Assets/PostprocessingAsset.hpp>
#include <Panda/GameLogic/GameContext.hpp>
#include <Panda/WorldCommands/CommandHistory.hpp>
#include <Panda/WorldCommands/Impl/EditAssetCommands.hpp>
#include <Panda/WorldCommands/Impl/SetMeshSlotMaterialCommand.hpp>

#include <Fern/Fonts/FontCatalog.hpp>

#include <algorithm>
#include <array>
#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace Editor {

using namespace PandaUI;

namespace {


    void invalidateThumbnail(Panda::AssetId id) {
        if (auto *thumbnails = Panda::AssetPreviews::shared()) { thumbnails->invalidate(id); }
    }

    // The names and the kinds of the fields of a material, as one number: what its shader gives it.
    uint64_t fieldSetOf(Panda::MaterialAsset &material) {
        uint64_t key = 0xCBF29CE484222325ull;
        for (const Panda::MaterialField &field : material.getInputs().inputs) {
            for (const char c : field.name) { key = (key ^ static_cast<uint8_t>(c)) * 0x100000001B3ull; }
            key = (key ^ static_cast<uint64_t>(field.type)) * 0x100000001B3ull;
        }
        return key;
    }

    /* ------------------------------ Texture ------------------------------ */

    // Import settings: live — they are written to the registry meta and reload the asset (no
    // document, no dirty state).
    class TextureEditor final : public AssetEditor {
    public:
        explicit TextureEditor(const AssetEditorContext &context)
            : m_context(context) {}

        void build(View &container) override {
            const Panda::AssetId id = m_context.asset;
            auto section = makeFormSection("IMPORT");
            Panda::AssetInfo::TextureSettings textureMeta;
            if (Panda::AssetHandlerEditor *handler = Panda::AssetHandlerEditor::current()) {
                const auto &registry = handler->getRegistry();
                auto infoIt = registry.find(id);
                if (infoIt != registry.end() && infoIt->second.type == Panda::AssetType::TEXTURE) {
                    textureMeta = std::get<Panda::AssetInfo::TextureSettings>(infoIt->second.settings);
                }
            }
            // The meta changes the GPU texture under the same id — the thumbnail cache drops the
            // old one. The two filters are written together: each row reads the other from here.
            auto filters = std::make_shared<std::pair<int, int>>(
                textureMeta.minFiltering == Miren::NEAREST ? 0 : textureMeta.minFiltering == Miren::LINEAR ? 1 : 2,
                textureMeta.magFiltering == Miren::NEAREST ? 0 : 1
            );
            const auto applyFiltering = [id, filters] {
                Panda::AssetHandlerEditor *handler = Panda::AssetHandlerEditor::current();
                if (!handler) { return; }
                const Miren::TextureFiltering minModes[] = {Miren::NEAREST, Miren::LINEAR, Miren::LINEAR_MIPMAP_LINEAR};
                const Miren::TextureFiltering magModes[] = {Miren::NEAREST, Miren::LINEAR};
                handler->import().setTextureFiltering(id, minModes[filters->first], magModes[filters->second]);
                invalidateThumbnail(id);
            };
            addComboRow(*section, "Minification", {"Nearest", "Linear", "Linear, between mips"}, filters->first,
                        [filters, applyFiltering](int index) {
                            if (index < 0 || index > 2) { return; }
                            filters->first = index;
                            applyFiltering();
                        })
                ->setHelp("How the texture is read where it is drawn smaller than it is. Between mips — smooth at any distance (needs Generate Mips)");
            addComboRow(*section, "Magnification", {"Nearest", "Linear"}, filters->second,
                        [filters, applyFiltering](int index) {
                            if (index < 0 || index > 1) { return; }
                            filters->second = index;
                            applyFiltering();
                        })
                ->setHelp("How the texture is read where it is drawn larger than it is. Nearest keeps the pixels of pixel art sharp");
            addToggleRow(*section, "Generate Mips", textureMeta.numMips > 0, [id](bool on) {
                // 16 is a full pyramid (backends clamp it to the actual size).
                if (Panda::AssetHandlerEditor *handler = Panda::AssetHandlerEditor::current()) { handler->import().setTextureMips(id, on ? 16 : 0); }
                invalidateThumbnail(id);
            })->setHelp("Smaller copies of the texture for where it is far away: no shimmer, a third more memory");
            // sRGB: color textures are decoded to linear on sampling, data textures (normals,
            // masks) must stay linear.
            addToggleRow(*section, "Color (sRGB)", textureMeta.srgb, [id](bool on) {
                if (Panda::AssetHandlerEditor *handler = Panda::AssetHandlerEditor::current()) { handler->import().setTextureSrgb(id, on); }
                invalidateThumbnail(id);
            })->setHelp("On for a picture of colors (base color, emissive, UI). Off for data: normals, roughness, metallic, occlusion, masks");
            addToggleRow(*section, "Compressed", textureMeta.compressed, [id](bool on) {
                if (Panda::AssetHandlerEditor *handler = Panda::AssetHandlerEditor::current()) { handler->import().setTextureCompressed(id, on); }
                invalidateThumbnail(id);
            })->setHelp("BC7: a quarter of the video memory and of the file, with a small loss. Off for what must be exact: pixel art, a lookup table");
            container.addSubview(section);
        }

    private:
        AssetEditorContext m_context;
    };

    /* ------------------------------ Material ------------------------------ */

    // A live editor: the shader and the fields are on the live asset. Edits are undo commands of the
    // document (a gesture merges into one step); the .mat is written on Save.
    // The shader of a material is a step of its history like a field: the change takes the fields of
    // the new shader (AssetDocuments::setMaterialShader matches them), undo gives back the old
    // shader and the values its fields had.
    class SetMaterialShaderCommand final : public Panda::WorldCommand {
    public:
        SetMaterialShaderCommand(Panda::AssetId material, Panda::AssetId before, Panda::AssetId after, Panda::MaterialData fields)
            : m_material(material)
            , m_before(before)
            , m_after(after)
            , m_fields(std::move(fields)) {}

        bool execute() override {
            return apply(m_after, nullptr);
        }
        bool undo() override {
            return apply(m_before, &m_fields);
        }

    private:
        bool apply(Panda::AssetId shader, const Panda::MaterialData *fields) {
            Panda::AssetHandlerEditor *handler = Panda::AssetHandlerEditor::current();
            if (!handler) { return false; }
            handler->documents().setMaterialShader(m_material, shader);
            Panda::AssetRef<Panda::MaterialAsset> material{m_material};
            Panda::MaterialAsset *asset = material.get();
            if (!asset) { return false; }
            if (fields) {
                for (const Panda::MaterialField &field : fields->inputs) {
                    if (!field.runtime && asset->getInputs().hasField(field.name)) { asset->restoreField(field); }
                }
            }
            asset->setChanged(true);
            invalidateThumbnail(m_material);
            return true;
        }

        Panda::AssetId m_material;
        Panda::AssetId m_before;
        Panda::AssetId m_after;
        Panda::MaterialData m_fields; // the values before the change
    };

    class MaterialEditor final : public AssetEditor {
    public:
        explicit MaterialEditor(const AssetEditorContext &context)
            : m_context(context) {}

        // A field the material takes shows the value of its parent: an edit of a parent is seen here.
        // The rows are the fields of the shader: a shader read again may bring or take some.
        bool outdated() override {
            Panda::AssetRef<Panda::MaterialAsset> material{m_context.asset};
            const uint64_t stamp = material ? material->parentsStamp() : 0;
            const uint64_t fields = material ? fieldSetOf(*material) : 0;
            if (stamp == m_parentsStamp && fields == m_fieldSet) { return false; }
            m_parentsStamp = stamp;
            m_fieldSet = fields;
            return true;
        }

        void build(View &container) override {
            const Panda::AssetId id = m_context.asset;
            // The shader and the fields come from the live asset (loaded lazily); the set of the
            // fields is synchronized with the shader.
            Panda::AssetRef<Panda::MaterialAsset> material{id};
            if (!material) { return; }

            auto section = makeFormSection("MATERIAL");

            // The shader is a reference like any other asset field: dropped from the Content
            // Browser, picked by a search of the shaders built into the engine (Unlit, Lit, PBR, the
            // modules') and of the project, a click shows where the file is. It always names one —
            // no clearing: a material with none ("shader": 0) renders as Lit and is shown as the
            // actual Lit. A change takes the fields of the new shader and rebuilds this form at the
            // next tick.
            Panda::AssetId currentShader = material->getShaderId();
            if (currentShader == 0) { currentShader = Panda::BuiltinAsset::LIT_SHADER; } // none → the Lit it is drawn with
            auto shaderWell = makeAssetWell("shader", static_cast<uint32_t>(currentShader), [this, id](uint32_t shader) {
                if (shader != 0) { setShader(id, Panda::AssetId(shader)); }
            }, /*required*/ true);
            section->addContent(std::make_shared<PropertyRow>("Shader", shaderWell));

            // The parent: the fields the material has no value of its own for are its parent's,
            // of the same name and value shape. An own value of a field the parent has is marked
            // as an override is, and Revert gives the field back to the parent.
            m_parentsStamp = material->parentsStamp();
            m_fieldSet = fieldSetOf(*material);
            const Panda::AssetId parentId = material->getParentId();
            auto parentWell = makeAssetWell("material", static_cast<uint32_t>(parentId), [this, id](uint32_t parent) {
                setParent(id, Panda::AssetId(parent));
            });
            auto parentRow = std::make_shared<PropertyRow>("Parent", parentWell);
            parentRow->setHelp("The material whose fields of the same name this one takes where it has no value of its own");
            section->addContent(parentRow);

            // The alpha mode of the material, when its shader has one: Cutout and Blend have
            // fields of their own.
            const Panda::MaterialAlphaMode alphaMode = material->alphaMode();
            for (const Panda::MaterialField &field : material->getInputs().inputs) {
                if (field.runtime) { continue; } // fed by the system every frame — not shown to the author
                const std::string fieldName = field.name;
                auto emitField = [this, id, fieldName](Panda::MaterialFieldValue value) {
                    editField(id, fieldName, std::move(value));
                };
                // A same-named system value is set by the engine (the wind of the world): the
                // field is visible with the ACTUAL value but inactive; below it — the explanation
                // and a link to the component of the world that controls it.
                const bool systemField = Panda::MaterialSystemValues::isSystem(field);
                const Panda::MaterialFieldValue &shownValue = material->resolve(field);
                // An own value where the parent has the field is an override: marked, and Revert
                // in the menu of its row gives the field back to the parent.
                const bool overridden = parentId != 0 && !field.inherited && material->parentField(field) != nullptr;
                const auto markOverride = [this, id, fieldName, overridden](const std::shared_ptr<PropertyRow> &row) {
                    row->setOverridden(overridden);
                    if (!overridden) { return; }
                    row->setOnContextMenu([this, id, fieldName](PropertyRow &menuRow, Point at) {
                        showOverrideMenu(menuRow, at, id, fieldName);
                    });
                };
                const auto markSystem = [systemField, &section, &fieldName](std::shared_ptr<View> widget) {
                    if (!systemField) { return; }
                    widget->setEnabled(false);
                    widget->layer().setOpacity(0.55f); // visually "non-editable"
                    auto hint = std::make_shared<Label>(std::string(Panda::MaterialSystemValues::hint(fieldName)));
                    hint->setFont(Typo::Caption);
                    hint->setTextRole(TextRole::Muted);
                    const std::string target = Panda::MaterialSystemValues::component(fieldName);
                    const ComponentInspector *source = editorExtensions().componentInspectors.find(target);
                    auto link = std::make_shared<Button>(source != nullptr ? source->displayName : "Show");
                    link->setStyle(ButtonStyle::Link);
                    link->setFont(Typo::Caption);
                    link->layout().setPadding(Edge::Horizontal, 4.f);
                    link->layout().setPadding(Edge::Vertical, 2.f);
                    link->setOnClick([target](Button &) { editorHost().showMain(target); });
                    link->setCollapsed(target.empty());
                    auto row = StackView::horizontal(6.f);
                    row->setAlignment(Align::Center);
                    row->addSubview(hint);
                    row->addSubview(link);
                    // An empty title holds the label column — the explanation sits under the widget.
                    section->addContent(std::make_shared<PropertyRow>("", row, false));
                };
                // The label is the name made readable; the name itself — what the .mat file
                // and the shader say — is the tooltip.
                const std::string title = humanizeIdentifier(fieldName);
                std::shared_ptr<PropertyRow> row;
                switch (field.type) {
                    case Panda::MaterialFieldType::FLOAT: {
                        auto widget = std::make_shared<NumberField>();
                        widget->setFont(Typo::Value);
                        widget->setValue(std::get<float>(shownValue));
                        widget->setOnValueChanged([emitField](NumberField &f) { emitField(f.getValue()); });
                        row = std::make_shared<PropertyRow>(title, widget);
                        section->addContent(row);
                        markSystem(widget);
                        break;
                    }
                    case Panda::MaterialFieldType::UINT: {
                        const uint32_t value = std::get<uint32_t>(shownValue);
                        // The fields the renderer reads by name (the render traits of a
                        // material) are shown as what they mean, not as numbers.
                        if (fieldName == "alphaMode") {
                            auto widget = std::make_shared<Combobox>();
                            widget->setItems({"Opaque", "Cutout", "Blend"});
                            widget->setSelectedIndex(static_cast<int>(std::min(value, 2u)));
                            widget->setOnSelectionChanged([this, emitField](Combobox &box) {
                                emitField(static_cast<uint32_t>(std::max(0, box.selectedIndex())));
                                // The fields of the other modes leave the form.
                                if (m_context.rebuild) { m_context.rebuild(); }
                            });
                            row = std::make_shared<PropertyRow>(title, widget);
                            row->setHelp(fieldName + ": Opaque; Cutout — a pixel below Alpha Cutoff is not drawn; "
                                                     "Blend — drawn over what is behind it, after the opaque surfaces");
                            section->addContent(row);
                            markSystem(widget);
                            markOverride(row);
                            continue;
                        }
                        // A flag is a switch, and its tooltip says what it turns on.
                        const char *flag = nullptr;
                        if (fieldName == "doubleSided") { flag = "both faces of the surface are drawn"; }
                        if (fieldName == "seasonal") { flag = "the leaves open, turn and fall with the year of the world"; }
                        if (flag != nullptr) {
                            auto widget = std::make_shared<Switch>();
                            widget->setOn(value != 0);
                            widget->setOnValueChanged([emitField](Switch &toggle) {
                                emitField(static_cast<uint32_t>(toggle.isOn() ? 1 : 0));
                            });
                            row = std::make_shared<PropertyRow>(title, widget, false);
                            row->setHelp(fieldName + ": " + flag);
                            section->addContent(row);
                            markSystem(widget);
                            markOverride(row);
                            continue;
                        }
                        auto widget = std::make_shared<NumberField>();
                        widget->setFont(Typo::Value);
                        widget->setStepValue(1.f);
                        widget->setMinimumValue(0.f);
                        widget->setMaximumValue(4294967040.f); // the largest uint32 a float holds
                        widget->setValue(static_cast<float>(value));
                        widget->setOnValueChanged([emitField](NumberField &f) {
                            emitField(static_cast<uint32_t>(std::max(0.f, f.getValue())));
                        });
                        row = std::make_shared<PropertyRow>(title, widget);
                        section->addContent(row);
                        markSystem(widget);
                        break;
                    }
                    // A raw vector is four numbers — phases, distances, a scale and an offset:
                    // whatever its shader reads from the components. (A color is a COLOR field.)
                    case Panda::MaterialFieldType::VEC4: {
                        const Panda::Vec4 v = std::get<Panda::Vec4>(shownValue);
                        const float values[4] = {v.x, v.y, v.z, v.w};
                        auto widget = std::make_shared<Panel>();
                        widget->setBackgroundColor(Color(0x00000000));
                        widget->layout().setFlexDirection(FlexDirection::Row);
                        widget->layout().setAlignItems(Align::Stretch);
                        widget->layout().setGap(6.f);
                        static const char *const COMPONENTS[4] = {"X", "Y", "Z", "W"};
                        std::array<NumberField *, 4> components{};
                        for (int i = 0; i < 4; i++) {
                            auto component = std::make_shared<NumberField>();
                            component->setFont(Typo::Value);
                            component->setValue(values[i]);
                            component->layout().setFlexGrow(1.f);
                            component->layout().setFlexShrink(1.f);
                            component->layout().setFlexBasis(0.f); // the four split the width equally
                            component->setAccessibilityIdentifier(COMPONENTS[i]);
                            components[i] = component.get();
                            widget->addSubview(component);
                        }
                        // The four live and die with the row, so each may read the others.
                        for (NumberField *component : components) {
                            component->setOnValueChanged([emitField, components](NumberField &) {
                                emitField(Panda::Vec4(
                                    components[0]->getValue(), components[1]->getValue(), components[2]->getValue(),
                                    components[3]->getValue()
                                ));
                            });
                        }
                        row = std::make_shared<PropertyRow>(title, widget);
                        section->addContent(row);
                        markSystem(widget);
                        break;
                    }
                    // An sRGB color (converted to linear on upload to the GPU).
                    case Panda::MaterialFieldType::COLOR: {
                        const Panda::Vec4 v = std::get<Panda::Vec4>(shownValue);
                        auto widget = std::make_shared<ColorWell>(Color(v.x, v.y, v.z, v.w));
                        // The fourth component of a color field is its to keep and to edit:
                        // the opacity of a base color, a factor a shader reads from the alpha.
                        widget->setSupportsAlpha(true);
                        widget->setOnColorChanged([emitField](ColorWell &w) {
                            const Color c = w.getSelectedColor();
                            emitField(Panda::Vec4(c.r, c.g, c.b, c.a));
                        });
                        row = std::make_shared<PropertyRow>(title, widget, false);
                        section->addContent(row);
                        markSystem(widget);
                        break;
                    }
                    case Panda::MaterialFieldType::TEXTURE: {
                        const uint32_t textureId =
                            static_cast<uint32_t>(std::get<Panda::AssetRef<Panda::Asset>>(shownValue).getId());
                        row = addAssetRow(*section, title.c_str(), "texture", textureId, [emitField](uint32_t tid) {
                            emitField(assetRefOf(tid));
                        });
                        break;
                    }
                    default: break;
                }
                if (row) {
                    row->setHelp(fieldName);
                    markOverride(row);
                    // A field of another alpha mode does nothing now.
                    if (fieldName == "alphaCutoff") {
                        row->setCollapsed(alphaMode != Panda::MaterialAlphaMode::Cutout);
                    }
                    if (fieldName == "transmissionFactor") {
                        row->setCollapsed(alphaMode != Panda::MaterialAlphaMode::Blend);
                    }
                }
            }
            container.addSubview(section);
        }

    private:
        void setShader(Panda::AssetId id, Panda::AssetId shaderId) {
            Panda::AssetRef<Panda::MaterialAsset> material{id};
            if (!material) { return; }
            const Panda::AssetId before = material->getShaderId();
            if (before == shaderId) { return; }
            SetMaterialShaderCommand command(id, before, shaderId, material->getInputs());
            editorHost().assetUndoStack(id).execute(command);
            // The field set has changed → rebuild the form (deferred: a widget must not be
            // destroyed from its own callback).
            if (m_context.rebuild) { m_context.rebuild(); }
        }

        void editField(Panda::AssetId id, const std::string &fieldName, Panda::MaterialFieldValue value) {
            Panda::AssetRef<Panda::MaterialAsset> material{id};
            Panda::MaterialAsset *asset = material.get();
            if (!asset || !asset->getInputs().hasField(fieldName)) { return; }
            // An undo command into the document stack; a series of gesture ticks merges into one
            // step (canMerge); execute applies it to the live asset and marks the document. The
            // value becomes the material's own.
            const Panda::MaterialField before = asset->getField(fieldName.c_str());
            Panda::MaterialField after = before;
            after.value = std::move(value);
            after.inherited = false;
            Panda::EditMaterialFieldCommand command(id, before, after);
            editorHost().assetUndoStack(id).execute(command);
            invalidateThumbnail(id);
            // The first own value of a field the parent has makes an override: its row is marked.
            if (before.inherited && asset->getParentId() != 0 && m_context.rebuild) { m_context.rebuild(); }
        }

        // The field goes back to the parent: its own value is dropped.
        void revertField(Panda::AssetId id, const std::string &fieldName) {
            Panda::AssetRef<Panda::MaterialAsset> material{id};
            Panda::MaterialAsset *asset = material.get();
            if (!asset || !asset->getInputs().hasField(fieldName)) { return; }
            const Panda::MaterialField before = asset->getField(fieldName.c_str());
            if (before.inherited) { return; }
            Panda::MaterialField after = before;
            after.inherited = true;
            Panda::EditMaterialFieldCommand command(id, before, after, /*gesture*/ false);
            editorHost().assetUndoStack(id).execute(command);
            invalidateThumbnail(id);
            if (m_context.rebuild) { m_context.rebuild(); }
        }

        void showOverrideMenu(PropertyRow &row, Point at, Panda::AssetId id, const std::string &fieldName) {
            Context *context = row.getContext();
            if (context == nullptr) { return; }
            auto menu = std::make_shared<Menu>();
            menu->addItem("Revert", [this, id, fieldName] { revertField(id, fieldName); });
            auto popup = std::make_shared<Popup>(menu, Rect(at.x, at.y, 0.f, 0.f));
            menu->setOnItemSelected([p = popup.get()] { p->dismiss(); });
            context->addOverlay(popup);
        }

        void setParent(Panda::AssetId id, Panda::AssetId parentId) {
            Panda::AssetRef<Panda::MaterialAsset> material{id};
            if (!material || material->getParentId() == parentId) { return; }
            const Panda::AssetRef<Panda::MaterialAsset> parent{parentId};
            if (parent && parent->takesFrom(material.get())) {
                LOG_WARN_EDITOR("Not its parent: that material takes its fields from this one.");
                if (m_context.rebuild) { m_context.rebuild(); } // the well shows the parent it has
                return;
            }
            Panda::SetMaterialParentCommand command(id, parentId);
            editorHost().assetUndoStack(id).execute(command);
            invalidateThumbnail(id);
            if (m_context.rebuild) { m_context.rebuild(); }
        }

        AssetEditorContext m_context;
        uint64_t m_parentsStamp = 0; // of the parents whose values the form shows
        uint64_t m_fieldSet = 0;     // of the fields the form has rows for
    };

    /* ------------------------------ Postprocessing ------------------------------ */

    // A postprocessing pass in terms of the form (edits go as a whole list).
    struct PassEdit {
        Panda::AssetId material = 0;
        bool enabled = true;
        uint32_t downsample = 1; // pass target resolution divisor: 1/2/4/8
    };

    // Resolution divisor of a postfx pass → the item index of the Full/1-2/1-4/1-8 combobox.
    int downsampleToIndex(uint32_t downsample) {
        if (downsample >= 8) { return 3; }
        if (downsample >= 4) { return 2; }
        if (downsample >= 2) { return 1; }
        return 0;
    }

    // The pass list: order, composition, enabled, downsample. Every edit is a discrete undo step
    // of the document and rebuilds the form at the next tick.
    class PostprocessingEditor final : public AssetEditor {
    public:
        explicit PostprocessingEditor(const AssetEditorContext &context)
            : m_context(context) {}

        void build(View &container) override {
            const Panda::AssetId id = m_context.asset;
            auto section = makeFormSection("POSTPROCESSING");
            Panda::AssetRef<Panda::PostprocessingAsset> asset{id};
            auto data = std::make_shared<std::vector<PassEdit>>();
            if (asset) {
                for (Panda::PostprocessingPass &pass : asset->getPasses()) {
                    data->push_back({pass.material.getId(), pass.enabled, pass.downsample});
                }
            }
            auto emit = [this, id, data] { commitPasses(id, *data); };

            // A chain with its own tonemap: the built-in fallback Tonemap is not added, passes
            // after the tonemap pass work in display space (glare/lens flare/afterimage). A single
            // switch of the asset, outside the undo stack of the passes.
            {
                auto ownTonemap = std::make_shared<Switch>();
                ownTonemap->setOn(asset ? asset->handlesTonemap() : false);
                ownTonemap->setOnValueChanged([id](Switch &t) {
                    Panda::AssetRef<Panda::PostprocessingAsset> target{id};
                    if (Panda::PostprocessingAsset *postprocessing = target.get()) {
                        postprocessing->setHandlesTonemap(t.isOn());
                        postprocessing->setChanged(true);
                    }
                });
                section->addContent(std::make_shared<PropertyRow>("Handles Tonemap", ownTonemap, false));
            }

            // "+" in the header — add a pass to the end.
            auto add = std::make_shared<IconButton>(Ic::Plus, Ic::HeaderSize, 23.f);
            add->setCornerRadius(Radius::sm);
            add->setTooltip("Add Pass");
            add->setOnClick([data, emit] {
                data->push_back({});
                emit();
            });
            section->setHeaderAccessory(add);

            for (std::size_t i = 0; i < data->size(); ++i) {
                // Switch and the material well on the first line; the resolution and the buttons are one
                // block that moves under the well when the tab is too narrow for one line.
                auto row = std::make_shared<Panel>();
                row->setBackgroundColor(Color(0x00000000));
                row->layout().setFlexDirection(FlexDirection::Row);
                row->layout().setFlexWrap(Wrap::Wrap);
                row->layout().setAlignItems(Align::Center);
                row->layout().setGap(6.f);

                auto enabled = std::make_shared<Switch>();
                enabled->setOn((*data)[i].enabled);
                enabled->setOnValueChanged([data, emit, i](Switch &t) {
                    (*data)[i].enabled = t.isOn();
                    emit();
                });
                row->addSubview(enabled);

                // Passes are regular materials (drop from the Content Browser).
                auto well = std::make_shared<AssetWell>(
                    static_cast<uint32_t>((*data)[i].material), "material",
                    [](uint32_t materialId) { return editorHost().assetTitle(Panda::AssetId(materialId)); },
                    [data, emit, i](uint32_t materialId) {
                        (*data)[i].material = Panda::AssetId(materialId);
                        emit();
                    },
                    [](uint32_t materialId) { editorHost().openAsset(Panda::AssetId(materialId)); }
                );
                well->layout().setMinWidth(Length::points(140.f)); // the title of the material stays readable
                row->addSubview(well);

                auto controls = std::make_shared<Panel>();
                controls->setBackgroundColor(Color(0x00000000));
                controls->layout().setFlexDirection(FlexDirection::Row);
                controls->layout().setAlignItems(Align::Center);
                controls->layout().setGap(6.f);
                controls->layout().setFlexShrink(0.f);

                // Pass target resolution: the item index = log2(divisor).
                auto resolution = std::make_shared<Combobox>();
                resolution->setItems({"Full", "1/2", "1/4", "1/8"});
                resolution->setSelectedIndex(downsampleToIndex((*data)[i].downsample));
                resolution->setOnSelectionChanged([data, emit, i](Combobox &c) {
                    (*data)[i].downsample = 1u << std::max(0, c.selectedIndex());
                    emit();
                });
                resolution->layout().setWidth(Length::points(62.f));
                controls->addSubview(resolution);

                auto up = std::make_shared<IconButton>(Ic::ChevronUp, Ic::RowSize, 22.f);
                up->setCornerRadius(Radius::sm);
                up->setTooltip("Move Up");
                up->setOnClick([data, emit, i] {
                    if (i == 0) { return; }
                    std::swap((*data)[i - 1], (*data)[i]);
                    emit();
                });
                auto remove = std::make_shared<IconButton>(Ic::Trash, Ic::RowSize, 22.f);
                remove->setCornerRadius(Radius::sm);
                remove->setTooltip("Remove Pass");
                remove->setOnClick([data, emit, i] {
                    data->erase(data->begin() + static_cast<std::ptrdiff_t>(i));
                    emit();
                });
                controls->addSubview(up);
                controls->addSubview(remove);
                row->addSubview(controls);

                section->addContent(std::make_shared<PropertyRow>("Pass " + std::to_string(i + 1), row));
            }
            container.addSubview(section);
        }

    private:
        void commitPasses(Panda::AssetId id, const std::vector<PassEdit> &passes) {
            Panda::AssetRef<Panda::PostprocessingAsset> asset{id};
            Panda::PostprocessingAsset *postprocessing = asset.get();
            if (!postprocessing) { return; }
            std::vector<Panda::PostprocessingPass> after;
            after.reserve(passes.size());
            for (const PassEdit &edit : passes) {
                Panda::PostprocessingPass pass;
                if (edit.material) { pass.material = Panda::AssetRef<Panda::Asset>(edit.material); }
                pass.enabled = edit.enabled;
                pass.downsample = edit.downsample;
                after.push_back(pass);
            }
            // An undo command into the document stack (the edits are discrete — each is its own
            // history step); execute applies it to the live asset.
            Panda::EditPostprocessingCommand command(id, postprocessing->getPasses(), std::move(after));
            editorHost().assetUndoStack(id).execute(command);
            // The list changes structurally (add/remove/move) → rebuild the form deferred.
            if (m_context.rebuild) { m_context.rebuild(); }
        }

        AssetEditorContext m_context;
    };

    /* ------------------------------ Mesh ------------------------------ */

    // The mesh document is the slot layout (the data file is untouchable): a slot replacement is
    // a discrete undo step of the document; Save writes the sidecar.
    class MeshEditor final : public AssetEditor {
    public:
        explicit MeshEditor(const AssetEditorContext &context)
            : m_context(context) {}

        void build(View &container) override {
            const Panda::AssetId id = m_context.asset;
            Panda::AssetHandlerEditor *handler = Panda::AssetHandlerEditor::current();
            if (!handler) { return; }
            const auto &registry = handler->getRegistry();
            auto infoIt = registry.find(id);
            if (infoIt == registry.end()) { return; }
            const auto *meshMeta = std::get_if<Panda::AssetInfo::MeshSettings>(&infoIt->second.settings);
            if (!meshMeta) { return; }

            auto section = makeFormSection("MATERIALS");
            Panda::AssetRef<Panda::ImportedMeshAsset> mesh{id};
            Panda::ImportedMeshAsset *meshAsset = mesh.get();
            for (size_t i = 0; i < meshMeta->materials.size(); i++) {
                const std::string slotName =
                    meshMeta->materials[i].name.empty() ? "Slot " + std::to_string(i) : meshMeta->materials[i].name;
                uint32_t current = 0;
                if (meshAsset && i < meshAsset->getSlotMaterials().size()) {
                    current = static_cast<uint32_t>(meshAsset->getSlotMaterials()[i].getId());
                }
                addAssetRow(*section, slotName.c_str(), "material", current, [this, id, i](uint32_t materialId) {
                    setSlotMaterial(id, i, Panda::AssetId(materialId));
                });
            }
            if (meshMeta->materials.empty()) {
                auto label = std::make_shared<Label>("No material slots");
                label->setFont(Typo::Item);
                label->setTextRole(TextRole::Secondary);
                section->addContent(std::make_shared<PropertyRow>("", label, false));
            }
            container.addSubview(section);
        }

    private:
        void setSlotMaterial(Panda::AssetId meshId, size_t slot, Panda::AssetId materialId) {
            Panda::AssetRef<Panda::ImportedMeshAsset> mesh{meshId};
            Panda::ImportedMeshAsset *asset = mesh.get();
            if (!asset || slot >= asset->getSlotMaterials().size()) { return; }
            const Panda::AssetId before = asset->getSlotMaterials()[slot].getId();
            if (before == materialId) { return; }
            Panda::SetMeshSlotMaterialCommand command(meshId, slot, before, materialId);
            editorHost().assetUndoStack(meshId).execute(command); // execute applies it and marks the asset
        }

        AssetEditorContext m_context;
    };

    /* ------------------------------ Font ------------------------------ */

    // A font has nothing to edit: the tab shows what the file declares (its name tables) and the
    // face itself at a few sizes, drawn by the editor's own UI from the bytes of the asset
    // (EditorHost::assetFont). A glyph the face lacks comes from the UI font — as it will in a game.
    class FontEditor final : public AssetEditor {
    public:
        explicit FontEditor(const AssetEditorContext &context)
            : m_context(context) {}

        void build(View &container) override {
            const Panda::AssetId id = m_context.asset;
            Panda::AssetHandlerEditor *handler = Panda::AssetHandlerEditor::current();
            if (!handler) { return; }
            const std::filesystem::path file = handler->getProjectPath() / handler->assetPath(id);
            const std::vector<Fern::Fonts::Face> faces = Fern::Fonts::facesOf(file);

            auto info = makeFormSection("FONT");
            const auto addText = [&info](const char *title, std::string text, bool muted) {
                auto label = std::make_shared<Label>(std::move(text));
                label->setFont(Typo::Body);
                if (muted) { label->setTextRole(TextRole::Secondary); }
                info->addContent(std::make_shared<PropertyRow>(title, label));
            };
            if (faces.empty()) {
                addText("Family", "Not a readable font file", true);
            } else {
                const Fern::Fonts::Face &face = faces.front();
                addText("Family", face.family, false);
                addText("Style", face.style.empty() ? "Regular" : face.style, false);
                addText("Weight", std::to_string(face.weight) + (face.italic ? " Italic" : ""), false);
                if (faces.size() > 1) { // a collection: the hosts draw the first face
                    addText("Faces", std::to_string(faces.size()) + " (the first one is used)", true);
                }
            }
            addText("File", file.filename().string(), true);
            container.addSubview(info);

            // The face at the sizes a game UI uses; the last line is Cyrillic and symbols — what a
            // Latin-only decorative font hands over to the fallback.
            auto preview = makeFormSection("PREVIEW");
            const FontFamily family = editorHost().assetFont(id);
            const char *samples[] = {
                "The quick brown fox jumps over the lazy dog",
                "Sphinx of black quartz, judge my vow 0123456789",
                "Съешь же ещё этих мягких французских булок — «да» & ✓",
            };
            const float sizes[] = {28.f, 20.f, 15.f};
            for (int i = 0; i < 3; ++i) {
                auto label = std::make_shared<Label>(samples[i]);
                label->setFont(Font(sizes[i], FontWeight::Regular, family));
                label->setNumberOfLines(0); // wraps to the tab width
                label->layout().setPadding(Edge::Vertical, 4.f);
                preview->addContent(label);
            }
            container.addSubview(preview);
        }

    private:
        AssetEditorContext m_context;
    };

    std::unique_ptr<AssetEditor> createTextureEditor(const AssetEditorContext &context) {
        return std::make_unique<TextureEditor>(context);
    }
    std::unique_ptr<AssetEditor> createMaterialEditor(const AssetEditorContext &context) {
        return std::make_unique<MaterialEditor>(context);
    }
    std::unique_ptr<AssetEditor> createPostprocessingEditor(const AssetEditorContext &context) {
        return std::make_unique<PostprocessingEditor>(context);
    }
    std::unique_ptr<AssetEditor> createMeshEditor(const AssetEditorContext &context) {
        return std::make_unique<MeshEditor>(context);
    }
    std::unique_ptr<AssetEditor> createFontEditor(const AssetEditorContext &context) {
        return std::make_unique<FontEditor>(context);
    }

} // namespace

void registerCoreAssetKinds(EditorExtensions &extensions) {
    // By the name of the kind in the registry of the engine (Extensions::assetKinds). What a kind
    // looks like anywhere in the editor — a cell of the Content Browser, a tab, a row of a picker
    // — is read here and nowhere else; a kind without a form of its own has no editor.
    extensions.assetKinds.add({"texture", Ic::FilePng, Color(0x12B69DFF), createTextureEditor});
    extensions.assetKinds.add({"cubemap", Ic::Globe, Color(0x12B69DFF), nullptr});
    extensions.assetKinds.add({"shader", Ic::FileCpp, Color(0xC98B5FFF), nullptr});
    extensions.assetKinds.add({"material", Ic::Material, Color(0x57B894FF), createMaterialEditor});
    extensions.assetKinds.add({"mesh", Ic::Mesh, Color(0x8B7FD1FF), createMeshEditor});
    extensions.assetKinds.add({"runtimeMesh", Ic::Mesh, Color(0x8B7FD1FF), nullptr});
    extensions.assetKinds.add({"world", Ic::AssetWorld, Color(0x6FC1FFFF), nullptr});
    extensions.assetKinds.add({"postfx", Ic::Sprite, Color(0xD16FA8FF), createPostprocessingEditor});
    extensions.assetKinds.add({"font", Ic::FileFont, Color(0xE0B35AFF), createFontEditor});
}

} // namespace Editor
