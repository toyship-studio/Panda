#include "CPandaUI/Host.hpp"

#include "CPandaUIRuntime.hpp"

namespace CPandaUI {

std::shared_ptr<PandaUI::View> view(const PUView *reference) {
    // Of a view an object of the caller owns (its peer) the owner holds the peer.
    return reference != nullptr ? owner(*reinterpret_cast<const Box<PandaUI::View> *>(reference)) : nullptr;
}

PUView *reference(const std::shared_ptr<PandaUI::View> &view) {
    return view != nullptr ? reinterpret_cast<PUView *>(new Box<PandaUI::View>{view}) : nullptr;
}

} // namespace CPandaUI
