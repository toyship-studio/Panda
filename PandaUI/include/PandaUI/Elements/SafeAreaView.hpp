#pragma once

#include "PandaUI/Core/Base.hpp"
#include "PandaUI/Elements/Panel.hpp"

namespace PandaUI {

// A panel that fills its superview and keeps what is in it off the edges of the window the device
// covers — the notch, the home indicator, the rounded corners: its padding is the safe area of the
// window (Context::getSafeAreaInsets), and follows it.
class SafeAreaView : public Panel {
public:
    SafeAreaView();

protected:
    void didMoveToWindow() override;
    void safeAreaInsetsDidChange() override;

private:
    void applyInsets();
};

} // namespace PandaUI
