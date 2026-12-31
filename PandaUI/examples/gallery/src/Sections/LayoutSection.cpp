#include "Sections/LayoutSection.hpp"

#include "Demo/DemoExample.hpp"
#include "Demo/DemoStyle.hpp"
#include "Demo/PageHeader.hpp"
#include "Demo/ThemedSurface.hpp"

#include <memory>

namespace PandaUI::Gallery {

LayoutSection::LayoutSection() {
    addSubviews();
    setupLayout();
    setupStyle();
}

std::shared_ptr<Panel> LayoutSection::makeBlock(float width, float height) const {
    auto block = std::make_shared<Panel>();
    block->layout().setSize({width, height});
    block->setBackgroundColor(ThemeColor::accent);
    block->layer().setCornerRadius(Radius::sm);
    return block;
}

std::shared_ptr<Panel> LayoutSection::makeStrip() const {
    // A strip container for demonstrating the layout.
    auto strip = std::make_shared<ThemedSurface>(SurfaceRole::SurfaceVariant, 6.f);
    strip->layout().setPadding(8.f);
    strip->layout().setGap(8.f);
    return strip;
}

void LayoutSection::addSubviews() {
    addSubview(
        std::make_shared<PageHeader>(
            "Layout",
            "Flex by default: direction, alignment, spacing, grow. A container may place what is in it another way."
        )
    );

    {
        auto example = std::make_shared<DemoExample>("Direction", "FlexDirection::Row and Column.");
        auto row = makeStrip();
        row->layout().setFlexDirection(FlexDirection::Row);
        for (int i = 0; i < 3; ++i) { row->addSubview(makeBlock(40.f, 40.f)); }
        auto column = makeStrip();
        column->layout().setFlexDirection(FlexDirection::Column);
        for (int i = 0; i < 3; ++i) { column->addSubview(makeBlock(40.f, 22.f)); }
        example->addContent(row);
        example->addContent(column);
        addSubview(example);
    }
    {
        auto example = std::make_shared<DemoExample>("Justify", "SpaceBetween along the main axis.");
        auto row = makeStrip();
        row->layout().setFlexDirection(FlexDirection::Row);
        row->layout().setJustifyContent(Justify::SpaceBetween);
        row->layout().setWidth(Length::points(320.f));
        for (int i = 0; i < 4; ++i) { row->addSubview(makeBlock(36.f, 36.f)); }
        example->addContent(row);
        addSubview(example);
    }
    {
        auto example = std::make_shared<DemoExample>("Align", "AlignItems::Center along the cross axis.");
        auto row = makeStrip();
        row->layout().setFlexDirection(FlexDirection::Row);
        row->layout().setAlignItems(Align::Center);
        row->addSubview(makeBlock(34.f, 24.f));
        row->addSubview(makeBlock(34.f, 52.f));
        row->addSubview(makeBlock(34.f, 38.f));
        example->addContent(row);
        addSubview(example);
    }
    {
        auto example = std::make_shared<DemoExample>("Spacer and grow", "Spacer and flexGrow push the elements apart.");
        auto row = makeStrip();
        row->layout().setFlexDirection(FlexDirection::Row);
        row->layout().setWidth(Length::points(320.f));
        row->addSubview(makeBlock(40.f, 36.f));
        row->addSubview(std::make_shared<Spacer>());
        row->addSubview(makeBlock(40.f, 36.f));
        example->addContent(row);
        addSubview(example);
    }
    {
        auto example = std::make_shared<DemoExample>(
            "The layout of a container",
            "View::setChildLayout: one card by Flex, by conditions between its views and by frames given by hand. "
            "The row of buttons is a Flex container in each of them, and the views stay the ones they are."
        );
        auto choice = std::make_shared<SegmentedControl>();
        choice->setSegments({"Flex", "Constraints", "Manual"});
        choice->setSelectedSegmentIndex(0);
        choice->setAccessibilityIdentifier("card-layout");
        choice->setOnSelectionChanged([this](SegmentedControl &sender) {
            const int layout = sender.selectedSegmentIndex();
            animate(Motion::standard, [this, layout] { layOutCard(layout); });
        });

        // What the card says for its Flex layout: a row, the field and the buttons of one share.
        m_card = makeStrip();
        m_card->layout().setFlexDirection(FlexDirection::Row);
        m_card->layout().setSize({336.f, 52.f});
        m_card->setAccessibilityIdentifier("card");
        m_field = std::make_shared<TextField>("Seat 12");
        m_field->setAccessibilityIdentifier("card-field");
        m_actions = std::make_shared<View>();
        m_actions->layout().setFlexDirection(FlexDirection::Row);
        m_actions->layout().setGap(8.f);
        for (const char *title : {"Book", "Hold"}) {
            auto button = std::make_shared<Button>(title);
            button->layout().setFlexBasis(0.f);
            button->layout().setFlexGrow(1.f);
            m_actions->addSubview(button);
        }
        for (const auto &part : {m_field, m_actions}) {
            part->layout().setFlexBasis(0.f);
            part->layout().setFlexGrow(1.f);
            m_card->addSubview(part);
        }
        example->addContent(choice);
        example->addContent(m_card);
        addSubview(example);
    }
}

void LayoutSection::layOutCard(int layout) {
    const LayoutItem card(m_card->layoutID()), field(m_field->layoutID()), actions(m_actions->layoutID());
    switch (layout) {
        case 1:
            // The field 96 wide on the left, the buttons take the rest.
            m_card->setChildLayout(
                ChildLayout::constraints({
                    field.left() == card.left() + 8.f,
                    field.top() == card.top() + 8.f,
                    field.bottom() == card.bottom() - 8.f,
                    field.width() == 96.f,
                    actions.left() == field.right() + 8.f,
                    actions.right() == card.right() - 8.f,
                    actions.top() == field.top(),
                    actions.bottom() == field.bottom(),
                })
            );
            break;
        case 2:
            m_card->setChildLayout(
                ChildLayout::manual({
                    {field.id, Rect(8.f, 8.f, 128.f, 36.f)},
                    {actions.id, Rect(152.f, 8.f, 176.f, 36.f)},
                })
            );
            break;
        default: m_card->setChildLayout(ChildLayout::flex()); break;
    }
}

void LayoutSection::setupLayout() {
    layout().setFlexDirection(FlexDirection::Column);
    layout().setGap(Style::PageGap);
}

void LayoutSection::setupStyle() {
    setBackgroundColor(Color(0x00000000));
}

} // namespace PandaUI::Gallery
