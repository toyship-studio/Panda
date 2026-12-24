#include "PandaUI/Elements/CollapsibleSection.hpp"

#include "PandaUI/Core/Animated.hpp"
#include "PandaUI/Core/Theme.hpp"
#include "PandaUI/Elements/Control.hpp"
#include "PandaUI/Elements/Disclosure.hpp"
#include "PandaUI/Elements/Label.hpp"
#include "PandaUI/Rendering/UIRenderer.hpp"
#include "PandaUI/Runtime/Context.hpp"

#include <utility>

namespace PandaUI {

// Group header: a clickable Control with a chevron arrow (drawn) and a caption.
class CollapsibleSection::Header : public Control {
public:
    Header(CollapsibleSection *owner, std::string title)
        : m_owner(owner) {
        layout().setFlexDirection(FlexDirection::Row);
        layout().setAlignItems(Align::Center);

        // The title takes what the accessory leaves: the accessory stands at the right edge.
        m_title = std::make_shared<Label>(std::move(title));
        m_title->layout().setFlexGrow(1.f);
        m_title->layout().setFlexShrink(1.f);
        addSubview(m_title);
        applyAppearance();
    }

    // The geometry and the title font of the appearance; the explicit setters of the section win.
    void applyAppearance() {
        const CollapsibleSectionAppearance &a = m_owner->appearance();
        layout().setHeight(Length::points(a.headerHeight));
        layout().setPadding(Edge::Left, a.headerPadLeft + a.disclosureSize + a.labelGap);
        layout().setPadding(Edge::Right, a.headerPadRight);
        layer().setCornerRadius(a.headerRadius);
        if (!m_hasTitleFont) { m_title->setFont(a.titleFont); }
        applyStyle();
        setNeedsDisplay();
    }

    void setTitle(std::string title) {
        m_title->setText(std::move(title));
    }
    void describeAccessibility(Accessibility &accessibility) const override {
        accessibility.role = "header";
        accessibility.label = m_title->getText();
    }
    void setExpandedVisual(bool expanded) {
        if (m_expanded == expanded) { return; }
        m_expanded = expanded;
        m_open = expanded ? 1.f : 0.f; // inside an animate() the arrow turns with the body
    }
    void setTitleFont(Font font) {
        m_hasTitleFont = true;
        m_title->setFont(font);
    }
    void setTitleColor(ThemeColor color) {
        m_hasTitleColor = true;
        m_title->setTextColor(color);
    }
    void setTitleLetterSpacing(float spacing) {
        m_title->setLetterSpacing(spacing);
    }
    void setHeaderFill(bool fill) {
        m_headerFill = fill;
        applyStyle();
    }
    void setAccessory(std::shared_ptr<View> view) {
        if (m_accessory == view) { return; }
        if (m_accessory) { m_accessory->removeFromSuperview(); }
        m_accessory = std::move(view);
        if (m_accessory) { addSubview(m_accessory); }
    }
    const Label &title() const {
        return *m_title;
    }
    bool headerFill() const {
        return m_headerFill;
    }
    const std::shared_ptr<View> &accessory() const {
        return m_accessory;
    }

protected:
    void performPrimaryAction() override {
        m_owner->toggleByClick();
    }
    void controlStateChanged(ControlState, ControlState) override {
        applyStyle();
    }
    void themeChanged() override {
        applyStyle();
        setNeedsDisplay();
    }
    void draw(Rect bounds) override {
        Context *context = getContext();
        if (!context) { return; }
        UIRenderer &renderer = context->getRenderer();

        const CollapsibleSectionAppearance &a = m_owner->appearance();
        const float cx = bounds.origin.x + a.headerPadLeft + a.disclosureSize * 0.5f;
        const float cy = bounds.origin.y + bounds.size.height * 0.5f;
        drawDisclosure(
            renderer,
            Point(cx, cy),
            m_open.presented(),
            a.chevronLong,
            a.chevronShort,
            a.chevronThickness,
            a.chevron.resolve()
        );
    }

private:
    void applyStyle() {
        const CollapsibleSectionAppearance &a = m_owner->appearance();
        if (!m_headerFill) {
            setBackgroundColor(Color(0x00000000)); // flat header (inspector components): no backing
        } else if (hasState(ControlState::Focused)) {
            setBackgroundColor(a.headerFocused);
        } else if (hasState(ControlState::Hovered) || hasState(ControlState::Highlighted)) {
            setBackgroundColor(a.headerHovered);
        } else {
            setBackgroundColor(a.headerBackground);
        }
        if (m_headerFill && a.headerImage) {
            layer().setBackgroundImage(a.headerImage);
        } else {
            layer().clearBackgroundImage();
        }
        if (!m_hasTitleColor) { m_title->setTextColor(a.titleColor); }
    }

    CollapsibleSection *m_owner;
    std::shared_ptr<Label> m_title;
    std::shared_ptr<View> m_accessory; // at the right edge; null — none
    bool m_expanded = true;
    Animated<float> m_open{*this, 1.f}; // how far the arrow is turned to "open"
    bool m_headerFill = true;
    bool m_hasTitleColor = false;
    bool m_hasTitleFont = false;
};

CollapsibleSection::CollapsibleSection()
    : CollapsibleSection(std::string()) {}

CollapsibleSectionAppearance &CollapsibleSection::defaultAppearance() {
    static CollapsibleSectionAppearance appearance;
    return appearance;
}

CollapsibleSection::CollapsibleSection(std::string title)
    : m_appearance(defaultAppearance()) {
    m_title = title;
    setBackgroundColor(Color(0x00000000));
    layout().setFlexDirection(FlexDirection::Column);

    m_header = std::make_shared<Header>(this, std::move(title));
    addSubview(m_header);

    m_body = std::make_shared<Panel>();
    m_body->setBackgroundColor(Color(0x00000000));
    m_body->layout().setFlexDirection(FlexDirection::Column);
    m_body->layout().setFlexShrink(0.f);
    m_body->layout().setWidth(Length::percent(100.f));
    addSubview(m_body);
    applyAppearance();
}

CollapsibleSection::~CollapsibleSection() = default;

void CollapsibleSection::setAppearance(const CollapsibleSectionAppearance &appearance) {
    m_appearance = appearance;
    applyAppearance();
}

void CollapsibleSection::applyAppearance() {
    const CollapsibleSectionAppearance &a = m_appearance;
    m_body->layout().setGap(a.bodyGap);
    m_body->layout().setPadding(Edge::Top, a.bodyPadding.top); // the gap between the header and the content
    m_body->layout().setPadding(Edge::Left, a.bodyPadding.left);
    m_body->layout().setPadding(Edge::Right, a.bodyPadding.right);
    m_body->layout().setPadding(Edge::Bottom, a.bodyPadding.bottom);
    m_header->applyAppearance();
}

void CollapsibleSection::setTitle(std::string title) {
    m_title = title;
    m_header->setTitle(std::move(title));
}

void CollapsibleSection::setTitleFont(Font font) {
    m_header->setTitleFont(font);
}

const Font &CollapsibleSection::titleFont() const {
    return m_header->title().getFont();
}

void CollapsibleSection::setTitleColor(ThemeColor color) {
    m_header->setTitleColor(color);
}

const ThemeColor &CollapsibleSection::titleColor() const {
    return m_header->title().getTextColor();
}

void CollapsibleSection::setTitleLetterSpacing(float spacing) {
    m_header->setTitleLetterSpacing(spacing);
}

float CollapsibleSection::titleLetterSpacing() const {
    return m_header->title().getLetterSpacing();
}

void CollapsibleSection::setHeaderFill(bool fill) {
    m_header->setHeaderFill(fill);
}

bool CollapsibleSection::headerFill() const {
    return m_header->headerFill();
}

void CollapsibleSection::setHeaderAccessory(std::shared_ptr<View> view) {
    m_header->setAccessory(std::move(view));
}

const std::shared_ptr<View> &CollapsibleSection::headerAccessory() const {
    return m_header->accessory();
}

void CollapsibleSection::addContent(std::shared_ptr<View> view) {
    m_body->addSubview(std::move(view));
}

void CollapsibleSection::setExpanded(bool expanded) {
    if (m_expanded == expanded) { return; }
    applyExpanded(expanded);
    if (m_onToggled) { m_onToggled(*this); }
}

void CollapsibleSection::applyExpanded(bool expanded) {
    m_expanded = expanded;
    m_header->setExpandedVisual(expanded);
    // The body leaves the layout and comes back to it: in an animate() it closes and opens under
    // the header, and what lies below the section moves with it.
    m_body->setCollapsed(!expanded);
}

void CollapsibleSection::toggleByClick() {
    // Only the section itself opens by the animation: what its owner does on the toggle is no
    // part of it.
    const bool expanded = !m_expanded;
    animate(m_appearance.animation, [this, expanded] { applyExpanded(expanded); });
    if (m_onToggled) { m_onToggled(*this); }
}

} // namespace PandaUI
