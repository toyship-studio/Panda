#include "PandaUI/Core/Style.hpp"

#include "PandaUI/Core/Theme.hpp"
#include "PandaUI/Core/View.hpp"

namespace PandaUI {

void applyElevation(View &view, Elevation elevation) {
    view.setBackgroundColor(ThemeColor::surface);
    view.layer().setCornerRadius(Radius::lg);
    view.layer().setBorderWidth(1.f);
    view.layer().setBorderColor(ThemeColor::border);
    view.layer().setShadow(elevation == Elevation::Modal ? Shadow::modal : Shadow::popover);
}

} // namespace PandaUI
