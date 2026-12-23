#pragma once

// For the host of an interface written in another language: the code that owns the window and
// shows what that language built. The language hands over a reference of the C ABI (PUView *);
// the host turns it into the view and sets it as the root of its window, in the copy of PandaUI
// the context of the window belongs to — the adapter has to be linked with that copy.
//
//     PUView *root = makeScreen();               // a function of the other language
//     window.setRootView(CPandaUI::view(root));  // PandaUI::Window, or Context::setRootView
//     pandaui_view_release(root);                // the window holds the view now

#include "CPandaUI/CPandaUI.h"

#include <PandaUI/Core/View.hpp>

#include <memory>

namespace CPandaUI {

// The view a reference stands for: the same object, held with its other owners — what the
// reference and the views above it hold stays held. Null for a null reference. The reference
// itself is left to its owner.
std::shared_ptr<PandaUI::View> view(const PUView *reference);

// One more owner of the view, for the other language: released there, once, by
// pandaui_view_release. Null for no view.
PUView *reference(const std::shared_ptr<PandaUI::View> &view);

} // namespace CPandaUI
