#include "Sections/AnimationSection.hpp"

#include "Demo/DemoExample.hpp"
#include "Demo/DemoStyle.hpp"
#include "Demo/PageHeader.hpp"

#include <memory>
#include <string>

namespace PandaUI::Gallery {

namespace {

    constexpr float TRACK_WIDTH = 320.f;
    constexpr float TRACK_HEIGHT = 36.f;
    constexpr float PUCK_SIZE = 28.f;
    constexpr float PUCK_INSET = 4.f;
    constexpr float MOVE_OFFSET = 48.f; // more than a chip is tall: it leaves the box whole

    std::shared_ptr<Panel> makeChip(const std::string &text) {
        auto chip = std::make_shared<Panel>();
        chip->setBackgroundColor(ThemeColor::control);
        chip->surface().setCornerRadius(6.f);
        chip->layout().setPadding(Edge::Horizontal, 14.f);
        chip->layout().setPadding(Edge::Vertical, 8.f);

        auto label = std::make_shared<Label>(text);
        label->setFont(Font(Style::BodyFont));
        chip->addSubview(label);
        return chip;
    }

    std::shared_ptr<Button> makeButton(const std::string &title, Button::ClickCallback action) {
        auto button = std::make_shared<Button>(title);
        button->setOnClick(std::move(action));
        return button;
    }

} // namespace

AnimationSection::AnimationSection() {
    addSubviews();
    setupLayout();
    setupStyle();
}

void AnimationSection::addSubviews() {
    addSubview(
        std::make_shared<PageHeader>(
            "Animation",
            "A change made inside View::animate is shown on its way. The view is where it goes at once — input and "
            "layout see it there; what is drawn follows by the Animation."
        )
    );
    addStackExample();
    addTransitionExample();
    addCurveExample();
}

void AnimationSection::addStackExample() {
    auto example = std::make_shared<DemoExample>(
        "A stack that changes",
        "insertSubview and removeSubview inside animate(Motion::standard, ...): a row opens and closes along the "
        "stack, the others go to their places."
    );
    auto column = StackView::vertical(Style::ContentGap);
    column->setAlignment(Align::Start);

    m_rows = StackView::vertical(6.f);
    m_rows->layout().setWidth(Length::points(260.f));
    for (int i = 0; i < 3; ++i) { m_rows->addSubview(makeChip("Row " + std::to_string(++m_rowsMade))); }

    auto buttons = StackView::horizontal(8.f);
    buttons->addSubview(makeButton("Add", [this](Button &) {
        m_rows->animate(Motion::standard, [this] {
            m_rows->insertSubview(makeChip("Row " + std::to_string(++m_rowsMade)), 1); // under the first row
        });
    }));
    buttons->addSubview(makeButton("Remove", [this](Button &) {
        if (m_rows->getSubviews().empty()) { return; }
        m_rows->animate(Motion::standard, [this] { m_rows->removeSubview(m_rows->getSubviews().front()); });
    }));
    buttons->addSubview(makeButton("Last to First", [this](Button &) {
        if (m_rows->getSubviews().size() < 2) { return; }
        // A subview of the stack put at another place stays what it is, and moves there.
        m_rows->animate(Motion::standard, [this] { m_rows->insertSubview(m_rows->getSubviews().back(), 0); });
    }));

    column->addSubview(buttons);
    column->addSubview(m_rows);
    example->addContent(column);
    addSubview(example);
}

void AnimationSection::addTransitionExample() {
    auto example = std::make_shared<DemoExample>(
        "Coming and going",
        "View::setTransition: Transition::fade() in its place, Transition::move(offset) from a place away — here from "
        "under the edge of a box that clips. A view of a row with no transition set opens along the row."
    );
    auto column = StackView::vertical(Style::ContentGap);
    column->setAlignment(Align::Start);

    auto row = StackView::horizontal(8.f);
    row->setAlignment(Align::Center);

    m_fading = makeChip("Fade");
    m_fading->setTransition(Transition::fade());
    row->addSubview(m_fading);

    auto drawer = std::make_shared<Panel>();
    drawer->setBackgroundColor(Color(0x00000000));
    drawer->setClipsToBounds(true);
    m_moving = makeChip("Move");
    m_moving->setTransition(Transition::move(Point(0.f, MOVE_OFFSET)));
    drawer->addSubview(m_moving);
    row->addSubview(drawer);

    m_flowing = makeChip("Along the row");
    row->addSubview(m_flowing);
    row->addSubview(makeChip("Neighbour"));

    column->addSubview(makeButton("Hide and Show", [this](Button &) {
        m_shown = !m_shown;
        m_fading->animate(Motion::standard, [this] {
            m_fading->setHidden(!m_shown);
            m_moving->setHidden(!m_shown);
            m_flowing->setCollapsed(!m_shown);
        });
    }));
    column->addSubview(row);
    example->addContent(column);
    addSubview(example);
}

void AnimationSection::addCurveExample() {
    auto example = std::make_shared<DemoExample>(
        "The curve",
        "An Animation is how long a change takes and how it moves on the way: a timing curve or a spring. "
        "setFrameOffset and setOpacity go by it."
    );
    auto column = StackView::vertical(Style::ContentGap);
    column->setAlignment(Align::Start);

    auto buttons = StackView::horizontal(8.f);
    buttons->addSubview(makeButton("Ease In Out", [this](Button &) { movePuck(Animation::easeInOut(0.4f)); }));
    buttons->addSubview(makeButton("Spring", [this](Button &) { movePuck(Animation::spring(0.4f)); }));
    buttons->addSubview(makeButton("Bouncy", [this](Button &) { movePuck(Animation::spring(0.5f, 0.3f)); }));
    buttons->addSubview(makeButton("Linear", [this](Button &) { movePuck(Animation::linear(0.4f)); }));

    auto track = std::make_shared<Panel>();
    track->setBackgroundColor(ThemeColor::control);
    track->surface().setCornerRadius(TRACK_HEIGHT * 0.5f);
    track->layout().setSize({TRACK_WIDTH, TRACK_HEIGHT});

    m_puck = std::make_shared<Panel>();
    m_puck->setBackgroundColor(ThemeColor::accent);
    m_puck->surface().setCornerRadius(PUCK_SIZE * 0.5f);
    m_puck->layout().setPositionType(PositionType::Absolute);
    m_puck->layout().setPosition(Edge::Left, Length::points(PUCK_INSET));
    m_puck->layout().setPosition(Edge::Top, Length::points(PUCK_INSET));
    m_puck->layout().setSize({PUCK_SIZE, PUCK_SIZE});
    track->addSubview(m_puck);

    column->addSubview(buttons);
    column->addSubview(track);
    example->addContent(column);
    addSubview(example);
}

void AnimationSection::movePuck(const Animation &animation) {
    m_puckAtEnd = !m_puckAtEnd;
    m_puck->animate(animation, [this] {
        m_puck->setFrameOffset(Point(m_puckAtEnd ? TRACK_WIDTH - PUCK_SIZE - 2.f * PUCK_INSET : 0.f, 0.f));
        m_puck->setOpacity(m_puckAtEnd ? 0.5f : 1.f);
    });
}

void AnimationSection::setupLayout() {
    layout().setFlexDirection(FlexDirection::Column);
    layout().setGap(Style::PageGap);
}

void AnimationSection::setupStyle() {
    setBackgroundColor(Color(0x00000000));
}

} // namespace PandaUI::Gallery
