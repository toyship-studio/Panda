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
    constexpr float BADGE_SIZE = 36.f;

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
            "A change made inside animate() is shown on its way. The view is where it goes at once — input and "
            "layout see it there; what is drawn follows by the Animation."
        )
    );
    addStackExample();
    addTransitionExample();
    addCurveExample();
    addTransformExample();
    addValueExample();
    addSequenceExample();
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
        animate(Motion::standard, [this] {
            m_rows->insertSubview(makeChip("Row " + std::to_string(++m_rowsMade)), 1); // under the first row
        });
    }));
    buttons->addSubview(makeButton("Remove", [this](Button &) {
        if (m_rows->getSubviews().empty()) { return; }
        animate(Motion::standard, [this] { m_rows->removeSubview(m_rows->getSubviews().front()); });
    }));
    buttons->addSubview(makeButton("Last to First", [this](Button &) {
        if (m_rows->getSubviews().size() < 2) { return; }
        // A subview of the stack put at another place stays what it is, and moves there.
        animate(Motion::standard, [this] { m_rows->insertSubview(m_rows->getSubviews().back(), 0); });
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
        "under the edge of a box that clips. Transitions add up (fade().combined(scale(0.6))), and the two ways may "
        "differ (asymmetric: it slides in and fades out). A view of a row with no transition set opens along the row."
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

    m_growing = makeChip("Fade and Scale");
    m_growing->setTransition(Transition::fade().combined(Transition::scale(0.6f)));
    row->addSubview(m_growing);

    m_sliding = makeChip("In and Out");
    m_sliding->setTransition(
        Transition::asymmetric(
            Transition::fade().combined(Transition::move(Point(0.f, -MOVE_OFFSET * 0.5f))), Transition::fade()
        )
    );
    row->addSubview(m_sliding);

    m_flowing = makeChip("Along the row");
    row->addSubview(m_flowing);
    row->addSubview(makeChip("Neighbour"));

    column->addSubview(makeButton("Hide and Show", [this](Button &) {
        m_shown = !m_shown;
        animate(Motion::standard, [this] {
            m_fading->setHidden(!m_shown);
            m_moving->setHidden(!m_shown);
            m_growing->setHidden(!m_shown);
            m_sliding->setHidden(!m_shown);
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
        "setOffset and setOpacity go by it."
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
    animate(animation, [this] {
        m_puck->setOffset(Point(m_puckAtEnd ? TRACK_WIDTH - PUCK_SIZE - 2.f * PUCK_INSET : 0.f, 0.f));
        m_puck->setOpacity(m_puckAtEnd ? 0.5f : 1.f);
    });
}

void AnimationSection::addTransformExample() {
    auto example = std::make_shared<DemoExample>(
        "Scale and rotation",
        "View::setScale and setRotation draw a view larger or turned, with everything in it and with what it clips, "
        "about its anchor (setTransformAnchor) — the layout does not know. The button in the card is pressed where it "
        "is seen."
    );
    auto column = StackView::vertical(Style::ContentGap);
    column->setAlignment(Align::Start);

    auto buttons = StackView::horizontal(8.f);
    buttons->addSubview(makeButton("Scale", [this](Button &) {
        m_cardLarge = !m_cardLarge;
        animate(Animation::spring(0.45f, 0.25f), [this] { m_card->setScale(m_cardLarge ? 1.35f : 1.f); });
    }));
    buttons->addSubview(makeButton("Turn", [this](Button &) {
        animate(Motion::standard, [this] { m_card->setRotation(m_card->getRotation() + 45.f); });
    }));
    buttons->addSubview(makeButton("Anchor", [this](Button &) {
        m_cardAtCorner = !m_cardAtCorner;
        m_card->setTransformAnchor(m_cardAtCorner ? Point(0.f, 0.f) : Point(0.5f, 0.5f));
    }));
    buttons->addSubview(makeButton("Reset", [this](Button &) {
        m_cardLarge = false;
        animate(Motion::standard, [this] {
            m_card->setScale(1.f);
            m_card->setRotation(0.f);
        });
    }));

    // Room around the card: what it is drawn over is not laid out again. What turns out of the
    // room is cut by it.
    auto stage = std::make_shared<Panel>();
    stage->setBackgroundColor(Color(0x00000000));
    stage->setClipsToBounds(true);
    stage->layout().setPadding(Edge::Horizontal, 72.f);
    stage->layout().setPadding(Edge::Vertical, 64.f);

    m_card = std::make_shared<Panel>();
    m_card->setBackgroundColor(ThemeColor::control);
    m_card->surface().setCornerRadius(10.f);
    m_card->setClipsToBounds(true);
    m_card->layout().setPadding(Edge::All, 14.f);
    m_card->layout().setGap(8.f);
    m_card->layout().setAlignItems(Align::Start);
    m_pressed = std::make_shared<Label>("Pressed 0 times");
    m_pressed->setFont(Font(Style::BodyFont));
    m_card->addSubview(m_pressed);
    m_card->addSubview(makeButton("Press", [this](Button &) {
        m_pressed->setText("Pressed " + std::to_string(++m_pressCount) + " times");
    }));
    // Half of it is outside the card: the rounded corner of the card cuts it, turned too.
    auto badge = std::make_shared<Panel>();
    badge->setBackgroundColor(ThemeColor::accent);
    badge->surface().setCornerRadius(BADGE_SIZE * 0.5f);
    badge->setUserInteractionEnabled(false);
    badge->layout().setPositionType(PositionType::Absolute);
    badge->layout().setPosition(Edge::Top, Length::points(-BADGE_SIZE * 0.5f));
    badge->layout().setPosition(Edge::Right, Length::points(-BADGE_SIZE * 0.5f));
    badge->layout().setSize({BADGE_SIZE, BADGE_SIZE});
    m_card->addSubview(badge);
    stage->addSubview(m_card);

    column->addSubview(buttons);
    column->addSubview(stage);
    example->addContent(column);
    addSubview(example);
}

void AnimationSection::addValueExample() {
    auto example = std::make_shared<DemoExample>(
        "Colors and values",
        "The colors of a surface set inside animate() go from one to the other. A view shows a value of its own on "
        "its way by keeping it as Animated<T> and drawing from presented(): the share of a ProgressBar is one."
    );
    auto column = StackView::vertical(Style::ContentGap);
    column->setAlignment(Align::Start);

    m_swatch = std::make_shared<Panel>();
    m_swatch->setBackgroundColor(ThemeColor::accent);
    m_swatch->surface().setCornerRadius(8.f);
    m_swatch->surface().setBorderWidth(2.f);
    m_swatch->surface().setBorderColor(ThemeColor::border);
    m_swatch->layout().setSize({TRACK_WIDTH, TRACK_HEIGHT});

    m_bar = std::make_shared<ProgressBar>();
    m_bar->layout().setWidth(Length::points(TRACK_WIDTH));
    m_bar->setProgress(0.25f);

    auto buttons = StackView::horizontal(8.f);
    buttons->addSubview(makeButton("Color", [this](Button &) {
        m_swatchWarm = !m_swatchWarm;
        animate(Animation::easeInOut(0.5f), [this] {
            m_swatch->setBackgroundColor(m_swatchWarm ? ThemeColor::warning : ThemeColor::accent);
            m_swatch->surface().setBorderColor(m_swatchWarm ? ThemeColor::danger : ThemeColor::border);
        });
    }));
    buttons->addSubview(makeButton("Progress", [this](Button &) {
        static constexpr float steps[] = {0.9f, 0.4f, 1.f, 0.1f, 0.65f};
        const float share = steps[m_barStep++ % 5];
        animate(Animation::spring(0.6f, 0.15f), [this, share] { m_bar->setProgress(share); });
    }));

    column->addSubview(buttons);
    column->addSubview(m_swatch);
    column->addSubview(m_bar);
    example->addContent(column);
    addSubview(example);
}

void AnimationSection::addSequenceExample() {
    auto example = std::make_shared<DemoExample>(
        "What comes after",
        "animate() takes a completion, called once when nothing of the change is on its way: the next step of a "
        "sequence starts there. Animation::repeatedForever goes on until the property is set again — the change that "
        "stops it starts from what is drawn."
    );
    auto column = StackView::vertical(Style::ContentGap);
    column->setAlignment(Align::Start);

    auto row = StackView::horizontal(24.f);
    row->setAlignment(Align::Center);
    m_shaker = makeChip("No");
    row->addSubview(m_shaker);
    m_pulse = std::make_shared<Panel>();
    m_pulse->setBackgroundColor(ThemeColor::accent);
    m_pulse->surface().setCornerRadius(PUCK_SIZE * 0.5f);
    m_pulse->layout().setSize({PUCK_SIZE, PUCK_SIZE});
    row->addSubview(m_pulse);
    m_finished = std::make_shared<Label>("Finished 0 times");
    m_finished->setFont(Font(Style::BodyFont));
    row->addSubview(m_finished);

    auto buttons = StackView::horizontal(8.f);
    buttons->addSubview(makeButton("Shake", [this](Button &) { shake(6); }));
    buttons->addSubview(makeButton("Pulse", [this](Button &) {
        m_pulsing = !m_pulsing;
        if (m_pulsing) {
            animate(Animation::easeInOut(0.6f).repeatedForever(true), [this] { m_pulse->setScale(1.4f); });
        } else {
            animate(Motion::standard, [this] { m_pulse->setScale(1.f); });
        }
    }));

    column->addSubview(buttons);
    column->addSubview(row);
    example->addContent(column);
    addSubview(example);
}

void AnimationSection::shake(int left) {
    // Each step starts where the one before it has ended. The page may be gone by then: a
    // completion takes what it needs by a weak pointer.
    const std::weak_ptr<View> weak = weak_from_this();
    if (left == 0) {
        animate(
            Animation::spring(0.3f, 0.4f),
            [this] { m_shaker->setOffset(Point()); },
            [weak] {
                if (const std::shared_ptr<View> self = weak.lock()) {
                    auto &section = static_cast<AnimationSection &>(*self);
                    section.m_finished->setText("Finished " + std::to_string(++section.m_finishedCount) + " times");
                }
            }
        );
        return;
    }
    const float side = left % 2 == 0 ? -10.f : 10.f;
    animate(
        Animation::easeInOut(0.07f),
        [this, side] { m_shaker->setOffset(Point(side, 0.f)); },
        [weak, left] {
            if (const std::shared_ptr<View> self = weak.lock()) {
                static_cast<AnimationSection &>(*self).shake(left - 1);
            }
        }
    );
}

void AnimationSection::setupLayout() {
    layout().setFlexDirection(FlexDirection::Column);
    layout().setGap(Style::PageGap);
}

void AnimationSection::setupStyle() {
    setBackgroundColor(Color(0x00000000));
}

} // namespace PandaUI::Gallery
