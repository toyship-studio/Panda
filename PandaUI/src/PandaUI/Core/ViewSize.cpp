#include "PandaUI/Core/View.hpp"

#include "PandaUI/Core/ViewInternal.hpp"
#include "PandaUI/Runtime/Context.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

// The size a view asks for: what it says itself (intrinsicContentSize, sizeThatFits), what its
// subviews need where it says nothing, and how the layout asks for both.

namespace PandaUI {

namespace {

    Size nothingSaid() {
        return Size(View::NO_INTRINSIC_METRIC, View::NO_INTRINSIC_METRIC);
    }

    // A box that lays what is in it out as `node` does. Its own size is on whole points and never
    // less than what is in it takes (YGNodeTypeText): a text is not cut for a part of a point.
    YGNodeRef boxLike(YGNodeConstRef node) {
        const YGNodeRef box = YGNodeNew();
        YGNodeSetNodeType(box, YGNodeTypeText);
        YGNodeStyleSetFlexDirection(box, YGNodeStyleGetFlexDirection(node));
        YGNodeStyleSetFlexWrap(box, YGNodeStyleGetFlexWrap(node));
        YGNodeStyleSetJustifyContent(box, YGNodeStyleGetJustifyContent(node));
        YGNodeStyleSetAlignItems(box, YGNodeStyleGetAlignItems(node));
        YGNodeStyleSetAlignContent(box, YGNodeStyleGetAlignContent(node));
        for (const YGEdge edge : {YGEdgeLeft, YGEdgeTop, YGEdgeRight, YGEdgeBottom}) {
            YGNodeStyleSetPadding(box, edge, YGNodeStyleGetPadding(node, edge).value);
        }
        for (const YGGutter gutter : {YGGutterColumn, YGGutterRow}) {
            YGNodeStyleSetGap(box, gutter, YGNodeStyleGetGap(node, gutter));
        }
        return box;
    }

    // A node and all there is in it once more.
    YGNodeRef copyOf(YGNodeRef node) {
        const YGNodeRef copy = YGNodeNew();
        YGNodeCopyStyle(copy, node);
        if (YGNodeHasMeasureFunc(node)) {
            YGNodeSetContext(copy, YGNodeGetContext(node));
            YGNodeSetMeasureFunc(copy, ViewInternal::measure);
        }
        for (size_t index = 0; index < YGNodeGetChildCount(node); ++index) {
            YGNodeInsertChild(copy, copyOf(YGNodeGetChild(node, index)), index);
        }
        return copy;
    }

    Size layOut(YGNodeRef box, float width, float height) {
        YGNodeCalculateLayout(box, width, height, YGDirectionLTR);
        return Size(YGNodeLayoutGetWidth(box), YGNodeLayoutGetHeight(box));
    }

    // `said`, and where it says nothing what is in the box needs in the size the rest comes to: a
    // text that wraps is as high as the width makes it.
    Size
    completed(YGNodeRef box, Size said, float width, YGMeasureMode widthMode, float height, YGMeasureMode heightMode) {
        if (said.width >= 0.f && said.height >= 0.f) { return said; }
        const auto settled = [](float own, float room, YGMeasureMode mode) {
            if (mode == YGMeasureModeExactly) { return room; }
            if (own < 0.f) { return YGUndefined; }
            return mode == YGMeasureModeAtMost ? std::min(own, room) : own;
        };
        const float settledHeight = settled(said.height, height, heightMode);
        Size needed = layOut(box, settled(said.width, width, widthMode), settledHeight);
        if (said.width < 0.f && widthMode == YGMeasureModeAtMost && needed.width > width) {
            needed = layOut(box, width, settledHeight);
        }
        return Size(said.width >= 0.f ? said.width : needed.width, said.height >= 0.f ? said.height : needed.height);
    }

    float resolved(float size, float room, YGMeasureMode mode) {
        switch (mode) {
            case YGMeasureModeExactly: return room;
            case YGMeasureModeAtMost: return std::min(size, room);
            case YGMeasureModeUndefined: return size;
        }
        return size;
    }

} // namespace

/* ------------------------------ For the layout ------------------------------ */

YGSize ViewInternal::measure(
    YGNodeConstRef node, float width, YGMeasureMode widthMode, float height, YGMeasureMode heightMode
) {
    const View &view = *static_cast<const View *>(YGNodeGetContext(node));
    ViewInternal &internal = *view.m_internal;
    // Yoga asks for what is inside the padding, a view says how large it is with it.
    const float insetX = YGNodeLayoutGetPadding(node, YGEdgeLeft) + YGNodeLayoutGetPadding(node, YGEdgeRight);
    const float insetY = YGNodeLayoutGetPadding(node, YGEdgeTop) + YGNodeLayoutGetPadding(node, YGEdgeBottom);
    width += insetX;
    height += insetY;

    internal.isAsked = true;
    Size size = view.sizeThatFits(
        Size(widthMode == YGMeasureModeUndefined ? 0.f : width, heightMode == YGMeasureModeUndefined ? 0.f : height)
    );
    internal.isAsked = false;
    // On its way to whole points a size a view says is not cut; a plain view has none, and shares
    // its edges with its neighbours.
    const bool says = size.width >= 0.f || size.height >= 0.f;
    YGNodeSetNodeType(const_cast<YGNodeRef>(node), says ? YGNodeTypeText : YGNodeTypeDefault);
    if (internal.saysSize) { size = completed(internal.content, size, width, widthMode, height, heightMode); }
    return {
        std::max(0.f, resolved(size.width, width, widthMode) - insetX),
        std::max(0.f, resolved(size.height, height, heightMode) - insetY),
    };
}

Size ViewInternal::contentSize(float width, float height) const {
    return layOut(content, width, height);
}

Size ViewInternal::fittingSize(Size said, Size room) const {
    const YGNodeRef from = container();
    const YGNodeRef box = boxLike(from);
    for (size_t index = 0; index < YGNodeGetChildCount(from); ++index) {
        YGNodeInsertChild(box, copyOf(YGNodeGetChild(from, index)), index);
    }
    const auto limit = [](float room) { return room > 0.f ? YGMeasureModeAtMost : YGMeasureModeUndefined; };
    const Size size = completed(box, said, room.width, limit(room.width), room.height, limit(room.height));
    YGNodeFreeRecursive(box);
    return size;
}

void ViewInternal::separateContent() {
    content = boxLike(ref);
    for (const YGEdge edge : {YGEdgeLeft, YGEdgeTop, YGEdgeRight, YGEdgeBottom}) {
        YGNodeStyleSetPadding(ref, edge, YGUndefined); // around the subviews, not around the view
    }
    for (size_t index = 0; YGNodeGetChildCount(ref) > 0; ++index) {
        const YGNodeRef subview = YGNodeGetChild(ref, 0);
        YGNodeRemoveChild(ref, subview);
        YGNodeInsertChild(content, subview, index);
    }
    // What changes in the view may change the size it says: it is asked again.
    YGNodeSetContext(content, YGNodeGetContext(ref));
    YGNodeSetDirtiedFunc(content, [](YGNodeConstRef node) {
        YGNodeMarkDirty(static_cast<const View *>(YGNodeGetContext(node))->m_internal->ref);
    });
    saysSize = true;
}

Size ViewInternal::roomOf(const View &view) {
    return view.m_internal->room;
}

Context *ViewInternal::textContext(const View &view) {
    if (view.m_context != nullptr) { return view.m_context; }
    if (Context::s_current != nullptr) { return Context::s_current; }
    return Context::s_contexts.empty() ? nullptr : Context::s_contexts.front();
}

void View::updateMeasure() {
    const bool leaf = m_internal->saysSize || (m_internal->content == nullptr && m_subviews.empty());
    if (leaf == YGNodeHasMeasureFunc(m_internal->ref)) { return; }
    YGNodeSetMeasureFunc(m_internal->ref, leaf ? ViewInternal::measure : nullptr);
    YGNodeSetNodeType(m_internal->ref, YGNodeTypeDefault); // until it says a size
}

void View::askForSize() {
    if (!m_needsLayout) { return; }
    for (const auto &subview : m_subviews) { subview->askForSize(); }
    if (m_internal->sizeIsKnown || m_internal->content != nullptr || m_subviews.empty()) { return; }
    m_internal->sizeIsKnown = true;
    // A view says its own size when it answers with another one than its subviews need, whatever
    // that is: told that they need this much, a plain view says the same.
    const auto saysAnother = [this](Size needed) {
        m_internal->assumed = needed;
        const Size size = sizeThatFits(Size());
        m_internal->assumed.reset();
        return size.width != needed.width || size.height != needed.height;
    };
    if (!saysAnother(Size()) && !saysAnother(Size(1000.5f, 1000.5f))) { return; }
    m_internal->separateContent();
    updateMeasure();
}

/* ------------------------------ For everyone ------------------------------ */

Size View::intrinsicContentSize() const {
    if (m_internal->assumed) { return *m_internal->assumed; }
    if (m_subviews.empty()) { return nothingSaid(); }
    if (m_internal->saysSize) { return m_internal->contentSize(YGUndefined, YGUndefined); }
    return fittingSize(nothingSaid(), Size());
}

Size View::sizeThatFits(Size size) const {
    const Size before = std::exchange(m_internal->room, size);
    const Size said = intrinsicContentSize();
    m_internal->room = before;
    if (m_internal->assumed || m_internal->isAsked) { return said; }
    return said.width >= 0.f && said.height >= 0.f ? said : fittingSize(said, size);
}

Size View::fittingSize(Size said, Size room) const {
    for (const auto &subview : m_subviews) { subview->askForSize(); }
    return m_internal->fittingSize(said, room);
}

void View::invalidateIntrinsicContentSize() {
    m_internal->sizeIsKnown = false;
    if (YGNodeHasMeasureFunc(m_internal->ref)) {
        YGNodeSetNodeType(m_internal->ref, YGNodeTypeText);
        YGNodeMarkDirty(m_internal->ref);
    }
    setNeedsLayout();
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
