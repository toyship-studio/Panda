#include "PandaEditorKit/Widgets/AssetWell.hpp"
#include <PandaEditorKit/Widgets/Typography.hpp>

#include "PandaEditorKit/EditorExtensions.hpp"
#include "PandaEditorKit/EditorHost.hpp"
#include "PandaEditorKit/Widgets/Icons.hpp"

#include <Foundation/GraphicsAPI.hpp>

namespace Editor {

using namespace PandaUI;

namespace {

    constexpr float WELL_HEIGHT = 28.f;  // = the height of text fields
    constexpr float PREVIEW_SIZE = 20.f; // square slot of the thumbnail/type icon in the field
    // The preview, a few letters of the name and the two buttons: narrower than this the field
    // names nothing. A row of a form too narrow for it puts the field under its label (PropertyRow).
    constexpr float MIN_WIDTH = 168.f;

    // The icon of the kind as the Content Browser shows it (EditorExtensions::assetKinds).
    const char *iconForKind(const std::string &kind) {
        const AssetKindUi *ui = editorExtensions().assetKinds.find(kind);
        return ui != nullptr && !ui->icon.empty() ? ui->icon.c_str() : Ic::FileGeneric;
    }

} // namespace

// The "preview + name" zone: a click reveals the asset, a double click selects it (an empty field,
// and one that names an asset built into the engine — nowhere to reveal it — opens the picker). A
// separate Control so that the replace/reset buttons are not part of the clickable area of the
// value.
class AssetWell::MainZone final : public Control {
public:
    explicit MainZone(AssetWell *owner)
        : m_owner(owner) {
        setCursor(Cursor::PointingHand);
        layout().setFlexGrow(1.f);
        layout().setFlexShrink(1.f);
        layout().setHeight(Length::points(WELL_HEIGHT));
        layout().setFlexDirection(FlexDirection::Row);
        layout().setAlignItems(Align::Center);
        layout().setPadding(Edge::Horizontal, 7.f);
        layout().setGap(6.f);
        surface().setCornerRadius(Radius::sm);
        surface().setBorderWidth(1.f);
    }

protected:
    bool pointerDown(PointerEvent &event) override {
        m_doubleClick = event.button == PointerButton::Left && event.clickCount >= 2;
        return Control::pointerDown(event);
    }
    // Both actions run on the release, like every click: selecting rebuilds the form this field
    // sits in, and the release is dispatched with its view kept alive.
    void performPrimaryAction() override {
        const uint32_t asset = m_owner->m_assetId;
        const bool doubleClick = m_doubleClick;
        m_doubleClick = false; // the next activation (the keyboard) is a plain click again
        if (!asset || editorHost().isBuiltinAsset(Panda::AssetId(asset))) {
            m_owner->openPicker();
        } else if (doubleClick) {
            if (m_owner->m_onSelect) { m_owner->m_onSelect(asset); }
        } else {
            editorHost().revealAsset(Panda::AssetId(asset));
        }
    }

private:
    AssetWell *m_owner;
    bool m_doubleClick = false; // the press that started this click was the second of a double click
};

AssetWell::AssetWell(
    uint32_t initial, std::string kind, std::function<std::string(uint32_t)> nameFor,
    std::function<void(uint32_t)> onChange, std::function<void(uint32_t)> onSelect
)
    : m_assetId(initial)
    , m_kind(std::move(kind))
    , m_nameFor(std::move(nameFor))
    , m_onChange(std::move(onChange))
    , m_onSelect(std::move(onSelect)) {
    setBackgroundColor(Color(0x00000000));
    layout().setFlexGrow(1.f);
    layout().setMinWidth(Length::points(MIN_WIDTH));
    layout().setFlexDirection(FlexDirection::Row);
    layout().setAlignItems(Align::Center);
    layout().setGap(3.f);

    m_main = std::make_shared<MainZone>(this);
    m_preview = std::make_shared<ImageView>();
    m_preview->setContentMode(ImageContentMode::Fit);
    m_preview->setUserInteractionEnabled(false);
    m_preview->layout().setSize({PREVIEW_SIZE, PREVIEW_SIZE});
    m_preview->layout().setFlexShrink(0.f);
    m_main->addSubview(m_preview);
    m_label = std::make_shared<Label>("");
    m_label->setFont(Typo::Item);
    m_label->layout().setFlexShrink(1.f);
    m_main->addSubview(m_label);
    addSubview(m_main);

    auto replace = std::make_shared<IconButton>(Ic::More, Ic::RowSize, WELL_HEIGHT);
    replace->setCornerRadius(Radius::sm);
    replace->setTooltip("Replace Asset");
    replace->setOnClick([this] { openPicker(); });
    m_replaceButton = replace;
    addSubview(replace);

    auto clear = std::make_shared<IconButton>(Ic::Clear, Ic::RowSize, WELL_HEIGHT);
    clear->setCornerRadius(Radius::sm);
    clear->setTooltip("Clear Asset");
    clear->setOnClick([this] { setValue(0); });
    m_clearButton = clear;
    addSubview(clear);

    applyStyle();
    refresh();
}

bool AssetWell::canAcceptDrop(const DragInfo &drag) {
    return drag.payload.type == "asset." + m_kind && !drag.payload.items.empty();
}

void AssetWell::dragEntered(const DragInfo &) {
    m_dropHovered = true;
    applyStyle();
}

void AssetWell::dragExited() {
    m_dropHovered = false;
    applyStyle();
}

bool AssetWell::performDrop(const DragInfo &drag) {
    m_dropHovered = false;
    applyStyle();
    setValue(static_cast<uint32_t>(drag.payload.items.front()));
    return true;
}

void AssetWell::setValue(uint32_t id) {
    m_assetId = id;
    refresh();
    if (m_onChange) { m_onChange(m_assetId); }
}

void AssetWell::openPicker() {
    Context *context = getContext();
    if (!context) { return; }
    const Rect frame = m_main->getWorldFrame();
    // The form may be rebuilt while the picker is open (an undo): the choice then finds no field.
    std::weak_ptr<View> alive = weak_from_this();
    editorHost().pickAsset(
        context, Point(frame.origin.x, frame.origin.y + frame.size.height), m_kind,
        [this, alive](uint32_t id) {
            if (!alive.expired()) { setValue(id); }
        }
    );
}

void AssetWell::describeAccessibility(PandaUI::Accessibility &accessibility) const {
    accessibility.role = "assetWell";
    accessibility.value = m_label->getText();
}

void AssetWell::setRequired(bool required) {
    m_required = required;
    refresh();
}

void AssetWell::refresh() {
    const std::string name = (m_assetId && m_nameFor) ? m_nameFor(m_assetId) : std::string();
    // An id with no asset behind it (the file is gone) is a reference to nothing, not an empty one.
    m_label->setText(!name.empty() ? name : m_assetId ? "Missing (" + m_kind + ")" : "None (" + m_kind + ")");
    m_label->setTextRole(name.empty() ? TextRole::Muted : TextRole::Primary);
    // A click shows where the asset lies; the way into it is not written on the field, so the
    // field says it: the document of the asset — its tab — opens by a double click.
    const bool builtin = m_assetId && editorHost().isBuiltinAsset(Panda::AssetId(m_assetId));
    m_main->setTooltip(builtin ? "Built into the engine" : !name.empty() ? "Double-click to open" : "");

    // Preview: the host's thumbnail (FBO → flip on GL); none — the type icon. The first request puts
    // the id into the render queue, the finished thumbnail is picked up by draw (see below).
    TextureHandle thumbnail;
    if (wantsThumbnail()) { thumbnail = editorHost().assetThumbnail(Panda::AssetId(m_assetId)); }
    m_thumbnailShown = thumbnail.isValid();
    if (thumbnail.isValid()) {
        m_preview->setTexture(thumbnail);
        m_preview->setFlipVertical(Foundation::ACTIVE_GRAPHICS_TRAITS.originBottomLeft);
        m_preview->setTintColor(Color(0xFFFFFFFF));
    } else {
        // The icon the asset has in the Content Browser; of the kind for an empty field and for an
        // asset the project does not have.
        const char *icon = m_assetId ? editorHost().assetIcon(Panda::AssetId(m_assetId)) : nullptr;
        m_preview->setTexture(icons().get(icon != nullptr ? icon : iconForKind(m_kind)));
        m_preview->setFlipVertical(false);
        m_preview->setTintColor(m_assetId ? Theme::current().textPrimary : Theme::current().textMuted);
    }

    const bool clearable = m_assetId != 0 && !m_required;
    m_clearButton->setHidden(!clearable);
    m_clearButton->layout().setDisplay(clearable ? Display::Flex : Display::None);
}

bool AssetWell::wantsThumbnail() const {
    // The kinds that have a picture of their own: a material and a model as the editor draws
    // them, a texture as its image.
    return m_assetId != 0 && (m_kind == "material" || m_kind == "texture" || m_kind == "mesh");
}

void AssetWell::draw(float offsetX, float offsetY) {
    // The thumbnail may have finished baking after the form was built — pick it up and stop polling.
    if (!m_thumbnailShown && wantsThumbnail()) {
        const TextureHandle ready = editorHost().assetThumbnail(Panda::AssetId(m_assetId));
        if (ready.isValid()) {
            m_thumbnailShown = true;
            m_preview->setTexture(ready);
            m_preview->setFlipVertical(Foundation::ACTIVE_GRAPHICS_TRAITS.originBottomLeft);
            m_preview->setTintColor(Color(0xFFFFFFFF));
        }
    }
    Panel::draw(offsetX, offsetY);
}

void AssetWell::applyStyle() {
    const Theme &t = Theme::current();
    m_main->setBackgroundColor(m_dropHovered ? t.controlHover : t.control);
    m_main->surface().setBorderColor(m_dropHovered ? t.accent : t.border);
}

void AssetWell::themeChanged() {
    applyStyle();
    refresh(); // the tint of the type icon depends on the theme
}

} // namespace Editor
