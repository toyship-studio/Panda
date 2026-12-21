#pragma once

#include "Demo/DemoComponent.hpp"

#include <memory>

namespace PandaUI::Gallery {

// An area that shows a context menu (an overlay at the pointer) for the secondary button of a mouse
// or a held finger.
// It demonstrates that Popup+Menu also work without an anchor button — from an arbitrary point.
class ContextMenuArea final : public DemoComponent {
public:
    ContextMenuArea();

private:
    void addSubviews() override;
    void setupLayout() override;
    void setupStyle() override;

    bool contextMenu(PandaUI::PointerEvent &event) override; // the secondary button, a held finger
    void showMenu(PandaUI::Point position);

    std::shared_ptr<PandaUI::Label> m_hint;
};

} // namespace PandaUI::Gallery
