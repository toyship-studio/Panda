#include "PandaUI/Core/ViewInternal.hpp"

#include "PandaUI/Core/View.hpp"
#include "PandaUI/Layout/FlexLayout.hpp"
#include "PandaUI/Runtime/Animator.hpp"
#include "PandaUI/Runtime/Context.hpp"

#include <atomic>
#include <cmath>
#include <utility>
#include <vector>

// The pass that gives the views their frames, and the size a view asks for on the way.

namespace PandaUI {

namespace {

    // A number no other view has, and none will: a rule that names a view that is gone names
    // nothing, never the view that came to its place in memory.
    LayoutID nextID() {
        static std::atomic<LayoutID> last{0};
        return ++last;
    }

    const TransactionRef &noTransaction() {
        static const auto *none = new TransactionRef();
        return *none;
    }

    Size nothingSaid() {
        return Size(View::NO_INTRINSIC_METRIC, View::NO_INTRINSIC_METRIC);
    }

    bool isFrame(const Rect &rect) {
        return std::isfinite(rect.origin.x) && std::isfinite(rect.origin.y) && std::isfinite(rect.size.width) &&
               std::isfinite(rect.size.height) && rect.size.width >= 0.f && rect.size.height >= 0.f;
    }

} // namespace

ViewInternal::ViewInternal()
    : id(nextID()) {}

ViewInternal::~ViewInternal() {
    FlexLayout::release(*this);
}

Point ViewInternal::centeredOrigin(Size size) const {
    return Point(std::round(centerX - size.width * 0.5f), std::round(centerY - size.height * 0.5f));
}

// Each edge goes to the nearest whole point. Of a view that says its size no part of a point is
// cut off: it starts no later and ends no sooner than it was to.
Rect ViewInternal::onWholePoints(Rect frame, bool keepsWholeSize) {
    const auto place = [keepsWholeSize](float start, float size, float &from, float &length) {
        const auto nearest = [](float value) { return std::floor(value + 0.5f); };
        const float end = start + size;
        from = keepsWholeSize ? std::floor(start) : nearest(start);
        const float to = !keepsWholeSize ? nearest(end) : size == std::floor(size) ? std::floor(end) : std::ceil(end);
        length = to - from;
    };
    Rect placed;
    place(frame.origin.x, frame.size.width, placed.origin.x, placed.size.width);
    place(frame.origin.y, frame.size.height, placed.origin.y, placed.size.height);
    return placed;
}

/* ------------------------------ What changed ------------------------------ */

void ViewInternal::invalidate(View &view) {
    view.m_internal->stale = true;
    invalidateSize(view);
}

void ViewInternal::invalidateSize(View &view) {
    for (View *each = &view; each != nullptr; each = each->m_superview) { each->m_internal->measureStale = true; }
    view.setNeedsLayout();
}

void ViewInternal::detach(View &view) {
    FlexLayout::unlink(view);
    view.m_superview = nullptr;
    // On its own it is the top of a tree, which the Flex layout places.
    view.m_internal->stale = true;
    view.m_internal->measureStale = true;
}

void ViewInternal::prepare(View &view) {
    const ViewInternal &internal = *view.m_internal;
    if (!internal.measureStale && !internal.stale) { return; }
    // What is in the view first: asked whether it says its size, the view may ask them.
    for (const auto &subview : view.m_subviews) { prepare(*subview); }
    findOutWhetherItSaysSize(view);
    FlexLayout::sync(view);
}

void ViewInternal::findOutWhetherItSaysSize(View &view) {
    ViewInternal &internal = *view.m_internal;
    if (internal.sizeIsKnown || internal.saysSize || internal.contentBox != nullptr || view.m_subviews.empty()) {
        return;
    }
    internal.sizeIsKnown = true;
    // A view says its own size when it answers with another one than its subviews need, whatever
    // that is: told that they need this much, a plain view says the same.
    const auto saysAnother = [&view, &internal](Size needed) {
        internal.assumed = needed;
        const Size size = view.sizeThatFits(Size());
        internal.assumed.reset();
        return size.width != needed.width || size.height != needed.height;
    };
    if (!saysAnother(Size()) && !saysAnother(Size(1000.5f, 1000.5f))) { return; }
    // For the layout around it the view is one item from now on, and its subviews are laid out
    // in the size it gets.
    internal.saysSize = true;
    internal.stale = true;
}

/* ------------------------------ The size a view asks for ------------------------------ */

Size ViewInternal::asked(const View &view, const LayoutProposal &proposal) {
    using Mode = LayoutProposal::Mode;
    ViewInternal &internal = *view.m_internal;
    if (view.m_subviews.empty() || internal.saysSize) {
        internal.isAsked = true;
        Size said = view.sizeThatFits(Size(
            proposal.widthMode == Mode::Unspecified ? 0.f : proposal.width,
            proposal.heightMode == Mode::Unspecified ? 0.f : proposal.height
        ));
        internal.isAsked = false;
        internal.keepsWholeSize = said.width >= 0.f || said.height >= 0.f;
        if (internal.saysSize) { said = completed(view, said, proposal); }
        return said;
    }
    if (const ContentBox *box = internal.contentBox.get()) {
        // The content lies over the view and counts for nothing in its size — unless the view
        // is as long as its content: then it is that long the way it scrolls, whatever the room
        // (it is the layout around that keeps the view to the room), and across as the room says.
        if (!box->inFlow) { return nothingSaid(); }
        LayoutProposal inner;
        if (box->growsY) { inner = inner.withWidth(proposal.widthMode, proposal.width); }
        if (box->growsX) { inner = inner.withHeight(proposal.heightMode, proposal.height); }
        return contentNeeds(view, inner);
    }
    return contentNeeds(view, proposal);
}

Size ViewInternal::contentNeeds(const View &view, const LayoutProposal &proposal, bool placing) {
    View &container = const_cast<View &>(view);
    ViewInternal &internal = *view.m_internal;
    prepare(container);
    LayoutContext context(container);
    context.m_placing = placing;
    const Size size = internal.childLayout.strategy()->measure(proposal, context);
    if (!context.hasFailed() && std::isfinite(size.width) && std::isfinite(size.height)) { return size; }
    // It cannot say: the subviews are taken to need what they have.
    if (internal.diagnostic == nullptr) {
        LayoutDiagnostic diagnostic = context.diagnostic();
        if (diagnostic.isOk()) {
            diagnostic = {LayoutStatus::InvalidInput, "the layout says a size that is not a number", internal.id, -1};
        }
        internal.diagnostic = std::make_unique<LayoutDiagnostic>(std::move(diagnostic));
    }
    return internal.contentBox != nullptr ? internal.contentBox->laidOut : view.m_frame.size;
}

Size ViewInternal::completed(const View &view, Size said, const LayoutProposal &proposal) {
    using Mode = LayoutProposal::Mode;
    if (said.width >= 0.f && said.height >= 0.f) { return said; }
    // The room the subviews are laid out in: a direction that is given or said is settled, the
    // other one is as much as they take.
    const auto settled = [](float own, float room, Mode mode, Mode &innerMode, float &inner) {
        if (mode == Mode::Exactly) {
            innerMode = Mode::Exactly;
            inner = room;
        } else if (own >= 0.f) {
            innerMode = Mode::Exactly;
            inner = mode == Mode::AtMost ? std::min(own, room) : own;
        }
    };
    LayoutProposal inner;
    settled(said.width, proposal.width, proposal.widthMode, inner.widthMode, inner.width);
    settled(said.height, proposal.height, proposal.heightMode, inner.heightMode, inner.height);
    Size needed = contentNeeds(view, inner);
    if (said.width < 0.f && proposal.widthMode == Mode::AtMost && needed.width > proposal.width) {
        needed = contentNeeds(view, inner.withWidth(Mode::Exactly, proposal.width));
    }
    return Size(said.width >= 0.f ? said.width : needed.width, said.height >= 0.f ? said.height : needed.height);
}

/* ------------------------------ The pass ------------------------------ */

void ViewInternal::layOut(View &top, const TransactionRef &transaction) {
    prepare(top);
    // A view that lies in no other is an item of no container: where it is and how large is by
    // what layout() says of it, as of an item of the Flex layout.
    ViewInternal &internal = *top.m_internal;
    internal.pending = FlexLayout::placeRoot(top);
    internal.hasPending = true;
    place(top, true, transaction);
}

LayoutProposal ViewInternal::boxRoom(const View &view, Size size) {
    using Mode = LayoutProposal::Mode;
    LayoutProposal room = LayoutProposal::exactly(size);
    const ContentBox *box = view.m_internal->contentBox.get();
    if (box == nullptr || !box->automatic) { return room; }
    if (box->growsX) { room = room.withWidth(Mode::Unspecified, 0.f); }
    if (box->growsY) { room = room.withHeight(Mode::Unspecified, 0.f); }
    return room;
}

Size ViewInternal::contentBoxSize(const View &view) {
    const ContentBox &box = *view.m_internal->contentBox;
    if (!box.automatic) { return box.size; }
    // As wide as the view, and as long as the subviews need the way it scrolls — no shorter
    // than the view, unless the view itself is as long as they are.
    const Size own = view.m_frame.size;
    const Size needed = contentNeeds(view, boxRoom(view, own), true);
    Size size = own;
    if (box.growsX) { size.width = box.inFlow ? needed.width : std::max(needed.width, own.width); }
    if (box.growsY) { size.height = box.inFlow ? needed.height : std::max(needed.height, own.height); }
    return size;
}

void ViewInternal::arrangeSubviews(View &view, bool needed) {
    ViewInternal &internal = *view.m_internal;
    // Subviews laid out in one calculation with the view above have their frames in it: they
    // are taken from there, and no layout is asked. All of them the first time, and after one
    // took a frame by itself (View::takeFrame); then those the calculation gave anew.
    if (internal.isJoined) { return FlexLayout::takeFrames(view, !std::exchange(internal.wasArranged, true)); }
    const Size own = view.m_frame.size;
    // The same subviews in a view of the same size come to the same frames: the layout is not
    // asked again.
    const bool same =
        internal.wasArranged && own.width == internal.arrangedSize.width && own.height == internal.arrangedSize.height;
    if (!needed && same) { return; }
    internal.wasArranged = true;
    internal.arrangedSize = own;
    const Size size = internal.contentBox != nullptr ? contentBoxSize(view) : own;

    LayoutContext context(view);
    LayoutResult result = internal.childLayout.strategy()->arrange(Rect(Point(), size), context);
    if (result.diagnostic.isOk() && context.hasFailed()) { result.diagnostic = context.diagnostic(); }

    // Each frame is looked at before any is given: all of them are taken, or none.
    const std::vector<std::shared_ptr<View>> &subviews = view.m_subviews;
    const auto itemAt = [&](size_t index) -> View * {
        const LayoutID item = result.frames[index].item;
        // In the order of the subviews, as most layouts give them, none has to be looked for.
        if (index < subviews.size() && subviews[index]->m_internal->id == item) { return subviews[index].get(); }
        return context.resolve(item);
    };
    for (size_t index = 0; result.diagnostic.isOk() && index < result.frames.size(); ++index) {
        const LayoutFrame &frame = result.frames[index];
        const View *item = itemAt(index);
        if (item == nullptr) {
            result.diagnostic = context.diagnostic();
        } else if (item == &view) {
            result.diagnostic = {
                LayoutStatus::InvalidInput, "the layout gave a frame to its own container", frame.item, -1
            };
        } else if (!isFrame(frame.frame)) {
            result.diagnostic = {
                LayoutStatus::InvalidInput,
                "the layout gave item " + std::to_string(frame.item) +
                    " a frame that is not a number or has a size below zero",
                frame.item,
                -1
            };
        }
    }
    if (!result.diagnostic.isOk()) {
        internal.diagnostic = std::make_unique<LayoutDiagnostic>(std::move(result.diagnostic));
        return;
    }
    internal.diagnostic.reset();
    if (internal.contentBox != nullptr) { internal.contentBox->laidOut = size; }
    for (size_t index = 0; index < result.frames.size(); ++index) {
        ViewInternal &item = *itemAt(index)->m_internal;
        item.pending = onWholePoints(result.frames[index].frame, item.keepsWholeSize);
        item.hasPending = true;
    }
}

void ViewInternal::place(View &view, bool shown, const TransactionRef &transaction) {
    ViewInternal &internal = *view.m_internal;
    const Rect before = view.m_frame;
    if (internal.hasPending) {
        internal.hasPending = false;
        view.m_frame = internal.pending;
        if (internal.centered) { view.m_frame.origin = internal.centeredOrigin(view.m_frame.size); }
    }
    const bool needed = std::exchange(view.m_needsLayout, false);

    const bool wasLaidOut = view.m_laidOut;
    view.m_laidOut = shown && !view.m_isCollapsed;
    if (view.m_laidOut && !wasLaidOut) { view.m_enteredIn = view.m_context ? view.m_context->m_layoutNumber : 0; }
    // A view that was shown where it was goes to its frame by the animation, and so does what is in
    // it. What comes new comes as a whole: nothing of it moves from a frame it had before.
    const TransactionRef &inner = wasLaidOut && view.m_laidOut && !view.enteredNow() ? transaction : noTransaction();
    // What is drawn in the place of the view while it is on its way follows it in any case.
    if (wasLaidOut && view.m_laidOut) { view.frameChanged(before, inner); }

    // The frames of the subviews, by the layout chosen for them. What is not shown is not laid
    // out: it keeps the frames it had, and is laid out when it is shown again.
    const bool hasContent = !view.m_subviews.empty() || internal.contentBox != nullptr;
    if (needed && !view.m_laidOut) { internal.wasArranged = false; }
    if (view.m_laidOut && hasContent) { arrangeSubviews(view, needed); }

    if (view.m_presentation && view.m_presentation->membersPending && view.m_context) {
        // Subviews came or went along this view: where each opens from and closes to is told by
        // the frames the others had and have (Animator::placeMembers).
        std::vector<Rect> framesBefore;
        std::vector<bool> wereLaidOut;
        framesBefore.reserve(view.m_subviews.size());
        wereLaidOut.reserve(view.m_subviews.size());
        for (const auto &subview : view.m_subviews) {
            framesBefore.push_back(subview->m_frame);
            wereLaidOut.push_back(subview->m_laidOut);
        }
        for (const auto &subview : view.m_subviews) { place(*subview, view.m_laidOut, inner); }
        view.m_context->m_animator->placeMembers(view, framesBefore, wereLaidOut);
    } else {
        for (const auto &subview : view.m_subviews) { place(*subview, view.m_laidOut, inner); }
    }
    view.layoutSubviews();
}

} // namespace PandaUI
