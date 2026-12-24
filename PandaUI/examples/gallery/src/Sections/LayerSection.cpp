#include "Sections/LayerSection.hpp"

#include "Demo/DemoExample.hpp"
#include "Demo/DemoStyle.hpp"
#include "Demo/PageHeader.hpp"

#include <memory>

namespace PandaUI::Gallery {

LayerSection::LayerSection() {
    addSubviews();
    setupLayout();
    setupStyle();
}

std::shared_ptr<Panel> LayerSection::makeTile() const {
    auto tile = std::make_shared<Panel>();
    tile->layout().setSize({76.f, 76.f});
    tile->setBackgroundColor(ThemeColor::accent);
    return tile;
}

void LayerSection::addSubviews() {
    addSubview(std::make_shared<PageHeader>("Layer", "A view's visual layer: corner radius, border, shadow, opacity."));

    {
        auto example = std::make_shared<DemoExample>("Corner radius", "Layer::setCornerRadius.");
        auto a = makeTile();
        a->layer().setCornerRadius(0.f);
        auto b = makeTile();
        b->layer().setCornerRadius(12.f);
        auto c = makeTile();
        c->layer().setCornerRadius(38.f);
        example->addContent(a);
        example->addContent(b);
        example->addContent(c);
        addSubview(example);
    }
    {
        auto example = std::make_shared<DemoExample>("Border", "Layer::setBorderWidth / setBorderColor.");
        auto tile = makeTile();
        tile->setBackgroundColor(ThemeColor::surface);
        tile->layer().setCornerRadius(10.f);
        tile->layer().setBorderWidth(2.f);
        tile->layer().setBorderColor(ThemeColor::accent);
        example->addContent(tile);
        addSubview(example);
    }
    {
        auto example = std::make_shared<DemoExample>("Shadow", "Layer::setShadow* (soft shadow).");
        auto tile = makeTile();
        tile->layer().setCornerRadius(12.f);
        tile->layer().setShadowOpacity(0.47f);
        tile->layer().setShadowOffset(Point(0.f, 6.f));
        tile->layer().setShadowRadius(16.f);
        example->addContent(tile);
        addSubview(example);
    }
    {
        auto example = std::make_shared<DemoExample>(
            "Per-corner radii", "Layer::setCornerRadii: CornerRadii::top / left, or four values (the tessellated path)."
        );
        auto top = makeTile();
        top->layer().setCornerRadii(CornerRadii::top(16.f));
        auto left = makeTile();
        left->layer().setCornerRadii(CornerRadii::left(38.f));
        auto mixed = makeTile();
        mixed->layer().setCornerRadii(CornerRadii(24.f, 4.f, 24.f, 4.f));
        mixed->layer().setBorderWidth(2.f);
        mixed->layer().setBorderColor(ThemeColor::textPrimary);
        example->addContent(top);
        example->addContent(left);
        example->addContent(mixed);
        addSubview(example);
    }
    {
        auto example = std::make_shared<DemoExample>(
            "Gradient", "Layer::setBackgroundGradient: two colors along a direction, with the corners."
        );
        auto vertical = makeTile();
        vertical->layer().setCornerRadius(12.f);
        vertical->layer().setBackgroundGradient(LayerGradient(ThemeColor::accent, ThemeColor::accentPressed));
        auto horizontal = makeTile();
        horizontal->layer().setCornerRadius(12.f);
        horizontal->layer().setBackgroundGradient(
            LayerGradient(ThemeColor::accentSecondary, ThemeColor::accent, GradientDirection::LeftToRight)
        );
        auto diagonal = makeTile();
        diagonal->layer().setCornerRadii(CornerRadii(24.f, 4.f, 24.f, 4.f));
        diagonal->layer().setBackgroundGradient(
            LayerGradient(ThemeColor::warning, ThemeColor::danger, GradientDirection::TopLeftToBottomRight)
        );
        example->addContent(vertical);
        example->addContent(horizontal);
        example->addContent(diagonal);
        addSubview(example);
    }
    {
        auto example = std::make_shared<DemoExample>(
            "Rounded clip",
            "clipsToBounds with a corner radius clips the subviews by the rounded shape (masksToBounds)."
        );
        auto clipped = makeTile();
        clipped->layer().setCornerRadius(24.f);
        clipped->setClipsToBounds(true);
        auto stripe = std::make_shared<Panel>();
        stripe->setBackgroundColor(ThemeColor::textPrimary);
        stripe->layout().setPositionType(PositionType::Absolute);
        stripe->layout().setPosition(Edge::Left, Length::points(-10.f));
        stripe->layout().setPosition(Edge::Top, Length::points(0.f));
        stripe->layout().setSize({96.f, 18.f});
        clipped->addSubview(stripe);
        auto unclipped = makeTile();
        unclipped->layer().setCornerRadius(24.f);
        auto stripe2 = std::make_shared<Panel>();
        stripe2->setBackgroundColor(ThemeColor::textPrimary);
        stripe2->layout().setPositionType(PositionType::Absolute);
        stripe2->layout().setPosition(Edge::Left, Length::points(-10.f));
        stripe2->layout().setPosition(Edge::Top, Length::points(0.f));
        stripe2->layout().setSize({96.f, 18.f});
        unclipped->addSubview(stripe2);
        example->addContent(clipped);
        example->addContent(unclipped);
        addSubview(example);
    }
    {
        auto example = std::make_shared<DemoExample>("Opacity", "View::setAlpha.");
        auto opaque = makeTile();
        opaque->layer().setCornerRadius(10.f);
        auto translucent = makeTile();
        translucent->layer().setCornerRadius(10.f);
        translucent->setAlpha(0.4f);
        example->addContent(opaque);
        example->addContent(translucent);
        addSubview(example);
    }
}

void LayerSection::setupLayout() {
    layout().setFlexDirection(FlexDirection::Column);
    layout().setGap(Style::PageGap);
}

void LayerSection::setupStyle() {
    setBackgroundColor(Color(0x00000000));
}

} // namespace PandaUI::Gallery
