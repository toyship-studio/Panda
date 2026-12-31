#include "PandaUI/Core/View.hpp"

#include "PandaUI/Core/ViewInternal.hpp"
#include "PandaUI/Runtime/Context.hpp"

#include <cmath>
#include <utility>

// The size a view asks for, as anyone may ask it: what it says itself (intrinsicContentSize,
// sizeThatFits), and what its subviews need where it says nothing. How the layout asks is in
// Layout/LayoutPass.cpp.

namespace PandaUI {

namespace {

    // No more than the room where there is an end to it.
    LayoutProposal noMoreThan(Size room) {
        using Mode = LayoutProposal::Mode;
        LayoutProposal proposal;
        if (room.width > 0.f) { proposal = proposal.withWidth(Mode::AtMost, room.width); }
        if (room.height > 0.f) { proposal = proposal.withHeight(Mode::AtMost, room.height); }
        return proposal;
    }

} // namespace

Size ViewInternal::roomOf(const View &view) {
    return view.m_internal->room;
}

Context *ViewInternal::textContext(const View &view) {
    if (view.m_context != nullptr) { return view.m_context; }
    if (Context::s_current != nullptr) { return Context::s_current; }
    return Context::s_contexts.empty() ? nullptr : Context::s_contexts.front();
}

Size View::intrinsicContentSize() const {
    if (m_internal->assumed) { return *m_internal->assumed; }
    if (m_subviews.empty()) { return Size(NO_INTRINSIC_METRIC, NO_INTRINSIC_METRIC); }
    // What the subviews need in the room the view is asked about (sizeThatFits) — as a text, they
    // may be higher where it is narrower. Asked by itself, without end.
    return ViewInternal::contentNeeds(*this, noMoreThan(m_internal->room));
}

Size View::sizeThatFits(Size size) const {
    const Size before = std::exchange(m_internal->room, size);
    const Size said = intrinsicContentSize();
    m_internal->room = before;
    if (m_internal->assumed || m_internal->isAsked) { return said; }
    if (said.width >= 0.f && said.height >= 0.f) { return said; }
    return ViewInternal::completed(*this, said, noMoreThan(size));
}

void View::invalidateIntrinsicContentSize() {
    ViewInternal &internal = *m_internal;
    internal.sizeIsKnown = false;
    // Of a view that says its size no part of a point is cut off, before it is asked too.
    if (internal.saysSize || (m_subviews.empty() && internal.contentBox == nullptr)) { internal.keepsWholeSize = true; }
    ViewInternal::invalidateSize(*this);
}

void View::sizeToFit() {
    Size size = sizeThatFits(Size());
    if (m_frame.size.width > 0.f && size.width > m_frame.size.width) {
        // What gets higher in the width the view has now wraps there, and keeps the width.
        const Size wrapped = sizeThatFits(Size(m_frame.size.width, 0.f));
        if (wrapped.height > size.height) { size = wrapped; }
    }
    size = Size(std::ceil(size.width), std::ceil(size.height));
    if (m_layout.getPositionType() == PositionType::Absolute) {
        m_layout.setSize(size);
    } else {
        // In the flow of its superview it asks for the size itself, every time.
        m_layout.setWidth(Length::autoValue());
        m_layout.setHeight(Length::autoValue());
    }
    takeFrame(Rect(m_frame.origin, size));
}

} // namespace PandaUI
