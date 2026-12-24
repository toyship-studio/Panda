#include "PandaUI/Elements/PropertyRow.hpp"

#include "PandaUI/Elements/Label.hpp"
#include "PandaUI/Elements/NumberField.hpp"
#include "PandaUI/Elements/Switch.hpp"

#include <utility>

namespace PandaUI {

PropertyRowAppearance &PropertyRow::defaultAppearance() {
    static PropertyRowAppearance appearance;
    return appearance;
}

PropertyRow::PropertyRow(std::string title)
    : m_appearance(defaultAppearance()) {
    setBackgroundColor(Color(0x00000000));
    layout().setFlexDirection(FlexDirection::Row);
    layout().setAlignItems(Align::Center);

    m_labelColumn = std::make_shared<Panel>();
    m_labelColumn->setBackgroundColor(Color(0x00000000));
    m_labelColumn->layout().setFlexDirection(FlexDirection::Column);
    m_labelColumn->layout().setJustifyContent(Justify::Center);
    addSubview(m_labelColumn);

    m_title = std::move(title);
    m_label = std::make_shared<Label>(m_title);
    m_label->setNumberOfLines(0); // a long title wraps instead of being cut; the row grows with it
    m_labelColumn->addSubview(m_label);
    applyAppearance();
}

void PropertyRow::setAppearance(const PropertyRowAppearance &appearance) {
    m_appearance = appearance;
    applyAppearance();
}

void PropertyRow::applyAppearance() {
    layout().setGap(m_appearance.gap);
    layout().setRowGap(m_appearance.wrapGap);
    layout().setMinHeight(Length::points(m_appearance.minHeight));
    m_label->setFont(m_appearance.labelFont);
    // Over a description the title is the name of a thing, not the label of a field. A value of
    // the object's own (setOverridden) is said by the accent.
    m_label->setTextColor(
        m_overridden ? ThemeColor::accentText : m_description ? m_appearance.describedLabelColor : m_appearance.labelColor
    );
    m_labelColumn->layout().setGap(m_appearance.descriptionGap);
    if (m_description) {
        m_description->setFont(m_appearance.descriptionFont);
        m_description->setTextColor(m_appearance.descriptionColor);
    }
    layout().setPadding(Edge::Vertical, m_description ? m_appearance.describedPadding : 0.f);
    applyPlacement();
}

void PropertyRow::applyPlacement() {
    Layout &label = m_labelColumn->layout();
    if (m_placement == PropertyRowPlacement::Trailing) {
        // The label takes what the editor leaves: nothing is cut to the width of a column.
        label.setWidth(Length::autoValue());
        label.setMinWidth(Length::autoValue());
        label.setMaxWidth(Length::autoValue());
        label.setFlexBasis(0.f);
        label.setFlexGrow(1.f);
        label.setFlexShrink(1.f);
    } else {
        if (m_labelWidth <= 0.f && m_appearance.labelShare > 0.f) {
            label.setWidth(Length::percent(m_appearance.labelShare * 100.f));
            label.setMinWidth(m_appearance.labelMinWidth);
            label.setMaxWidth(m_appearance.labelMaxWidth);
        } else {
            label.setWidth(m_labelWidth > 0.f ? m_labelWidth : m_appearance.labelMinWidth);
            // The limits are of a share: a column of its own width may be narrower than they are.
            label.setMinWidth(Length::autoValue());
            label.setMaxWidth(Length::autoValue());
        }
        label.setFlexBasis(Length::autoValue());
        label.setFlexGrow(0.f);
        label.setFlexShrink(0.f); // the label keeps the column width
    }
    const bool fill = m_placement == PropertyRowPlacement::Fill;
    // A filling editor that does not fit beside the label goes under it (the class comment). A
    // single line stays in the middle of a row taller than it.
    layout().setFlexWrap(fill ? Wrap::Wrap : Wrap::NoWrap);
    layout().setAlignContent(Align::Center);
    if (!m_editor) { return; }
    m_editor->layout().setFlexGrow(fill ? 1.f : 0.f);
    m_editor->layout().setFlexShrink(fill ? 1.f : 0.f);
    // From nothing, so that only its minimum width decides whether the editor fits the line: it
    // takes what the label leaves either way.
    m_editor->layout().setFlexBasis(fill ? Length::points(0.f) : Length::autoValue());
    setNeedsLayout();
}

PropertyRow::PropertyRow(std::string title, std::shared_ptr<View> editor, bool fill)
    : PropertyRow(std::move(title)) {
    setEditor(std::move(editor), fill);
}

PropertyRow::~PropertyRow() = default;

void PropertyRow::setTitle(std::string title) {
    m_title = std::move(title);
    refreshLabel();
}

void PropertyRow::setMixed(bool mixed) {
    if (m_mixed == mixed) { return; }
    m_mixed = mixed;
    refreshLabel();
}

void PropertyRow::setOverridden(bool overridden) {
    if (m_overridden == overridden) { return; }
    m_overridden = overridden;
    if (overridden && !m_overrideBar) {
        // A bar in the margin of the form, outside the flow of the row: nothing moves.
        m_overrideBar = std::make_shared<Panel>();
        m_overrideBar->setUserInteractionEnabled(false);
        m_overrideBar->setBackgroundColor(ThemeColor::accent);
        m_overrideBar->layout().setPositionType(PositionType::Absolute);
        m_overrideBar->layout().setPosition(Edge::Left, Length::points(-6.f));
        m_overrideBar->layout().setPosition(Edge::Top, Length::points(5.f));
        m_overrideBar->layout().setPosition(Edge::Bottom, Length::points(5.f));
        m_overrideBar->layout().setWidth(Length::points(2.f));
        addSubview(m_overrideBar);
    }
    if (m_overrideBar) { m_overrideBar->setCollapsed(!overridden); }
    applyAppearance();
}

void PropertyRow::refreshLabel() {
    m_label->setText(m_mixed ? "* " + m_title : m_title);
}

void PropertyRow::setLabelNumberOfLines(int numberOfLines) {
    m_label->setNumberOfLines(numberOfLines);
}

int PropertyRow::labelNumberOfLines() const {
    return m_label->getNumberOfLines();
}

void PropertyRow::setLabelWidth(float width) {
    if (m_labelWidth == width) { return; }
    m_labelWidth = width;
    applyPlacement();
}

void PropertyRow::setDescription(std::string description) {
    if (description.empty()) {
        if (m_description) {
            m_description->removeFromSuperview();
            m_description.reset();
            applyAppearance();
        }
        return;
    }
    if (!m_description) {
        m_description = std::make_shared<Label>(description);
        m_description->setNumberOfLines(0);
        m_labelColumn->addSubview(m_description);
        applyAppearance();
    } else {
        m_description->setText(std::move(description));
    }
}

const std::string &PropertyRow::description() const {
    static const std::string NONE;
    return m_description ? m_description->getText() : NONE;
}

void PropertyRow::setHelp(std::string help) {
    m_labelColumn->setTooltip(std::move(help));
}

void PropertyRow::setIndent(float indent) {
    m_labelColumn->layout().setPadding(Edge::Left, indent);
}

void PropertyRow::setEditor(std::shared_ptr<View> editor, bool fill) {
    if (m_editor) { m_editor->removeFromSuperview(); }
    m_editor = std::move(editor);
    m_scrubField = dynamic_cast<NumberField *>(m_editor.get());
    m_scrubbing = false;
    // The label of a number is its handle: the cursor says it can be dragged.
    m_labelColumn->setCursor(m_scrubField ? Cursor::ResizeEW : Cursor::Inherit);
    if (!m_editor) { return; }

    if (fill) {
        m_placement = PropertyRowPlacement::Fill;
    } else if (m_appearance.trailingSwitches && dynamic_cast<Switch *>(m_editor.get()) != nullptr) {
        m_placement = PropertyRowPlacement::Trailing;
    } else {
        m_placement = PropertyRowPlacement::Leading;
    }
    addSubview(m_editor);
    applyPlacement();
}

void PropertyRow::setPlacement(PropertyRowPlacement placement) {
    if (m_placement == placement) { return; }
    m_placement = placement;
    applyPlacement();
}

bool PropertyRow::contextMenu(PointerEvent &event) {
    if (!m_onContextMenu) { return false; }
    m_onContextMenu(*this, event.position);
    return true;
}

bool PropertyRow::pointerDown(PointerEvent &event) {
    if (m_scrubField == nullptr || event.button != PointerButton::Left || !m_scrubField->isEnabled() ||
        !m_labelColumn->pointInside(event.locationInView(m_labelColumn.get()))) {
        return false;
    }
    m_scrubbing = true;
    m_scrubX = event.position.x;
    m_scrubField->beginScrub();
    return true;
}

bool PropertyRow::pointerMove(PointerEvent &event) {
    if (!m_scrubbing || m_scrubField == nullptr) { return false; }
    const float pixels = event.position.x - m_scrubX;
    m_scrubX = event.position.x;
    if (pixels != 0.f) { m_scrubField->scrub(pixels, event.isShiftDown, event.isAltDown); }
    return true;
}

bool PropertyRow::pointerUp(PointerEvent &) {
    if (!m_scrubbing) { return false; }
    m_scrubbing = false;
    if (m_scrubField != nullptr) { m_scrubField->endScrub(); }
    return true;
}

void PropertyRow::interactionCancelled() {
    if (m_scrubbing && m_scrubField != nullptr) { m_scrubField->endScrub(); }
    m_scrubbing = false;
    Panel::interactionCancelled();
}

} // namespace PandaUI
