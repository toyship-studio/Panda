#include "UI/Panels/ContentBrowserCells.hpp"

#include <Foundation/GraphicsAPI.hpp>
#include <PandaEditorKit/EditorExtensions.hpp>
#include <PandaEditorKit/EditorHost.hpp>
#include <PandaEditorKit/Widgets/Icons.hpp>
#include <PandaEditorKit/Widgets/Typography.hpp>

#include <algorithm>
#include <utility>

namespace Editor {

using namespace PandaUI;

namespace {

    const Color FOLDER_COLOR = Color(0xC9A45FFF);
    const Color CLEAR = Color(0x00000000);
    const Color UNTINTED = Color(0xFFFFFFFF);

    // The picture of an asset is a frame of the renderer: OpenGL keeps those upside down.
    void showPicture(ImageView &view, TextureHandle picture, float side) {
        view.setImage(picture);
        view.setFlippedVertical(Foundation::ACTIVE_GRAPHICS_TRAITS.originBottomLeft);
        view.setTintColor(UNTINTED);
        view.layout().setSize({side, side});
    }

    void showIcon(ImageView &view, const char *icon, ThemeColor tint, float side) {
        view.setImage(icons().get(icon));
        view.setFlippedVertical(false);
        view.setTintColor(tint);
        view.layout().setSize({side, side});
    }

    std::shared_ptr<ImageView> makePictureView() {
        auto view = std::make_shared<ImageView>();
        view->setContentMode(ImageContentMode::ScaleAspectFit);
        view->setUserInteractionEnabled(false);
        return view;
    }

} // namespace

/* ------------------------------ The look of a kind ------------------------------ */

Color colorForType(const std::string &type, bool folder) {
    if (folder) { return FOLDER_COLOR; }
    if (const AssetKindUi *ui = editorExtensions().assetKinds.find(type)) { return ui->color; }
    return Color(0x8A8A8AFF);
}

const char *iconForType(const std::string &type, bool folder) {
    if (folder) { return Ic::Folder; }
    if (const AssetKindUi *ui = editorExtensions().assetKinds.find(type); ui && !ui->icon.empty()) {
        return ui->icon.c_str();
    }
    return Ic::FileGeneric;
}

const char *iconForFile(Panda::AssetId asset, const std::string &type) {
    const char *icon = asset != Panda::AssetId(0) ? editorHost().assetIcon(asset) : nullptr;
    return icon != nullptr ? icon : iconForType(type, false);
}

/* ------------------------------ A folder of the tree ------------------------------ */

FolderCell::FolderCell() {
    setBackgroundColor(CLEAR);
    layout().setFlexDirection(FlexDirection::Row);
    layout().setAlignItems(Align::Center);
    layout().setGap(7.f);
    addSubview(makeIcon(Ic::Folder, Ic::RowSize, FOLDER_COLOR));
    m_label = std::make_shared<Label>("");
    m_label->setFont(Typo::Body);
    addSubview(m_label);
}

void FolderCell::setText(const std::string &text) {
    m_label->setText(text);
}

/* ------------------------------ A file of the grid ------------------------------ */

AssetCell::AssetCell() {
    setBackgroundColor(CLEAR);
    layout().setFlexDirection(FlexDirection::Column);
    layout().setAlignItems(Align::Center);
    layout().setJustifyContent(Justify::Start); // the previews of a row stand on one line
    layout().setGap(5.f);
    layout().setPadding(Edge::Horizontal, 4.f);
    layout().setPadding(Edge::Top, 4.f);

    m_preview = std::make_shared<Panel>();
    m_preview->layout().setSize({PREVIEW_SIDE, PREVIEW_SIDE}); // square: thumbnails are letterboxed
    m_preview->layout().setJustifyContent(Justify::Center);
    m_preview->layout().setAlignItems(Align::Center);
    m_preview->layer().setCornerRadius(Radius::md);
    m_preview->layer().setBorderWidth(1.f);
    m_icon = makePictureView();
    m_preview->addSubview(m_icon);
    addSubview(m_preview);

    m_label = std::make_shared<Label>("");
    m_label->setFont(Typo::Item);
    m_label->setTextRole(TextRole::Secondary);
    m_label->setTextAlignment(TextAlignment::Center);
    m_label->setNumberOfLines(2);
    m_label->setClipsToBounds(true);
    m_label->layout().setWidth(Length::percent(100.f));
    addSubview(m_label);
}

void AssetCell::bind(
    const std::string &name,
    const std::string &type,
    const char *icon,
    bool folder,
    bool registered,
    TextureHandle thumbnail,
    bool broken
) {
    const bool typed = folder || registered;
    if (thumbnail.isValid()) {
        // The thumbnail is already square (fitted with margins) — it takes the whole slot.
        showPicture(*m_icon, thumbnail, PREVIEW_SIDE);
    } else {
        const ThemeColor tint = typed ? ThemeColor(colorForType(type, folder)) : ThemeColor::textDim;
        showIcon(*m_icon, typed ? icon : Ic::FileGeneric, tint, folder ? 52.f : 46.f);
    }
    m_preview->setBackgroundColor(folder ? ThemeColor(CLEAR) : ThemeColor::input);
    m_preview->layer().setBorderColor(folder ? ThemeColor(CLEAR) : broken ? ThemeColor::danger : ThemeColor::borderMed);
    m_label->setText(name);
    m_label->setTextRole(typed ? TextRole::Secondary : TextRole::Muted);
}

/* ------------------------------ A row of the list ------------------------------ */

ListCell::ListCell() {
    setBackgroundColor(CLEAR);
    layout().setFlexDirection(FlexDirection::Row);
    layout().setAlignItems(Align::Center);
    layout().setGap(6.f);

    // The slot is as wide as it is tall, so the names of a list stand on one line whatever stands
    // in it.
    m_slot = std::make_shared<Panel>();
    m_slot->setBackgroundColor(CLEAR);
    m_slot->setUserInteractionEnabled(false);
    m_slot->setClipsToBounds(true);
    m_slot->layout().setJustifyContent(Justify::Center);
    m_slot->layout().setAlignItems(Align::Center);
    m_slot->layout().setFlexShrink(0.f);
    m_icon = makePictureView();
    m_slot->addSubview(m_icon);
    addSubview(m_slot);

    m_name = std::make_shared<Label>("");
    m_name->setFont(Typo::Body);
    m_name->layout().setFlexShrink(1.f);
    addSubview(m_name);

    m_detail = std::make_shared<Label>("");
    m_detail->setFont(Typo::Caption);
    m_detail->setTextRole(TextRole::Dim);
    m_detail->layout().setFlexShrink(4.f); // the folder gives way first
    addSubview(m_detail);
}

void ListCell::bind(
    const std::string &name,
    const char *icon,
    ThemeColor tint,
    bool registered,
    bool broken,
    const std::string &detail,
    float rowHeight,
    TextureHandle thumbnail
) {
    const float smallest = Ic::RowSize + 2.f;
    const float slot = std::max(smallest, rowHeight - 6.f);
    m_slot->layout().setSize({slot, slot});
    if (thumbnail.isValid()) {
        showPicture(*m_icon, thumbnail, slot);
        m_slot->layer().setCornerRadius(Radius::sm);
    } else {
        // The sign of a kind grows with the row, not as far as a picture would: it says what the
        // file is, it does not show it.
        showIcon(*m_icon, icon, tint, std::min(slot, smallest + (slot - smallest) * 0.5f));
        m_slot->layer().setCornerRadius(0.f);
    }
    m_name->setText(name);
    if (broken) {
        m_name->setTextColor(ThemeColor::danger);
    } else {
        m_name->setTextRole(registered ? TextRole::Primary : TextRole::Muted);
    }
    m_detail->setText(detail);
    m_detail->setCollapsed(detail.empty());
}

/* ------------------------------ A folder of the path ------------------------------ */

Crumb::Crumb(const std::string &text, Panda::path_t folder, bool current, std::function<void()> onClick)
    : m_folder(std::move(folder))
    , m_current(current)
    , m_onClick(std::move(onClick)) {
    setCursor(Cursor::PointingHand);
    setBackgroundColor(CLEAR);
    layout().setFlexDirection(FlexDirection::Row);
    layout().setAlignItems(Align::Center);
    layout().setPadding(Edge::Horizontal, 3.f);
    // A path longer than its row gives way from the head: the folders above shorten to a few
    // letters ("Ass… › Show… › Materials"), the folder shown keeps its whole name.
    layout().setFlexShrink(current ? 0.f : 1.f);
    layout().setMinWidth(Length::points(current ? 0.f : 26.f));
    m_label = std::make_shared<Label>(text);
    m_label->setFont(Typo::Body);
    m_label->setLineBreakMode(LineBreakMode::ByTruncatingTail);
    m_label->layout().setFlexShrink(1.f);
    addSubview(m_label);
    if (!current) { setTooltip(text); } // a shortened name is read here
    applyStyle();
}

void Crumb::performPrimaryAction() {
    if (m_onClick) { m_onClick(); }
}

void Crumb::controlStateChanged(ControlState, ControlState) {
    applyStyle();
}

void Crumb::themeChanged() {
    applyStyle();
}

// A folder of the path is a button by its name, whether the name is shown whole or not.
void Crumb::describeAccessibility(Accessibility &accessibility) const {
    accessibility.role = "button";
    accessibility.label = m_label->getText();
    accessibility.selected = m_current;
    accessibility.atomic = true;
}

void Crumb::applyStyle() {
    const bool hot = hasState(ControlState::Hovered) || hasState(ControlState::Highlighted);
    m_label->setTextRole((m_current || hot) ? TextRole::Primary : TextRole::Secondary);
}

} // namespace Editor
