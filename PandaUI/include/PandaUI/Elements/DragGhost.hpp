#pragma once

#include "PandaUI/Core/View.hpp"

#include <memory>
#include <string>

namespace PandaUI {

class Panel;

// Drag "ghost": a small caption bubble that follows the cursor during a drag. A passive layer of
// the context (it catches no input), shown by its drag session, which moves it with the cursor.
class DragGhost : public View {
public:
    explicit DragGhost(std::string text);

    void setCursorPosition(Point position);
    void describeAccessibility(Accessibility &accessibility) const override {
        accessibility.role = "dragGhost";
    }

private:
    std::shared_ptr<Panel> m_bubble;
};

} // namespace PandaUI
