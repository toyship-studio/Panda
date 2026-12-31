#include "PandaUI/Layout/FlexLayout.hpp"

#include "PandaUI/Core/View.hpp"
#include "PandaUI/Core/ViewInternal.hpp"

#include <yoga/Yoga.h>

#include <algorithm>
#include <vector>

namespace PandaUI {

// The nodes of Yoga a view has. `item` is the view as an item of the Flex container it lies in
// — or the root of a tree, of a view that lies in no other. `content` is the root of a tree
// apart for its subviews, of a view the layout around it takes for one item. A Flex container
// that is laid out together with the one above has its subviews under its `item`.
struct FlexNodes {
    YGNodeRef item = nullptr;
    YGNodeRef content = nullptr;
};

namespace {

    YGAlign toYoga(Align align) {
        switch (align) {
            case Align::Auto: return YGAlignAuto;
            case Align::Start: return YGAlignFlexStart;
            case Align::Center: return YGAlignCenter;
            case Align::End: return YGAlignFlexEnd;
            case Align::Stretch: return YGAlignStretch;
        }
        return YGAlignAuto;
    }

    YGJustify toYoga(Justify justify) {
        switch (justify) {
            case Justify::Start: return YGJustifyFlexStart;
            case Justify::Center: return YGJustifyCenter;
            case Justify::End: return YGJustifyFlexEnd;
            case Justify::SpaceBetween: return YGJustifySpaceBetween;
            case Justify::SpaceAround: return YGJustifySpaceAround;
            case Justify::SpaceEvenly: return YGJustifySpaceEvenly;
        }
        return YGJustifyFlexStart;
    }

    LayoutProposal::Mode fromYoga(YGMeasureMode mode) {
        switch (mode) {
            case YGMeasureModeExactly: return LayoutProposal::Mode::Exactly;
            case YGMeasureModeAtMost: return LayoutProposal::Mode::AtMost;
            case YGMeasureModeUndefined: break;
        }
        return LayoutProposal::Mode::Unspecified;
    }

    // A length, by the three functions Yoga is given one with.
    void setLength(
        YGNodeRef node,
        Length length,
        void (*points)(YGNodeRef, float),
        void (*percent)(YGNodeRef, float),
        void (*automatic)(YGNodeRef)
    ) {
        switch (length.unit) {
            case Length::Unit::Auto: automatic(node); break;
            case Length::Unit::Points: points(node, length.value); break;
            case Length::Unit::Percent: percent(node, length.value); break;
        }
    }

    void setPosition(YGNodeRef node, YGEdge edge, Length position) {
        switch (position.unit) {
            case Length::Unit::Auto: YGNodeStyleSetPosition(node, edge, YGUndefined); break;
            case Length::Unit::Points: YGNodeStyleSetPosition(node, edge, position.value); break;
            case Length::Unit::Percent: YGNodeStyleSetPositionPercent(node, edge, position.value); break;
        }
    }

    // A margin, a padding or a gap of nothing is left unsaid: what nobody said is nothing to
    // Yoga too, and it finds that sooner than it reads a zero — on every edge of every node.
    float spacing(float value) {
        return value != 0.f ? value : YGUndefined;
    }

    // Yoga marks a node when a value is another one, and only then: what is given again costs a
    // comparison.
    void applyItem(YGNodeRef node, const LayoutItemProperties &item) {
        YGNodeStyleSetDisplay(node, item.display == Display::Flex ? YGDisplayFlex : YGDisplayNone);
        YGNodeStyleSetPositionType(
            node, item.positionType == PositionType::Absolute ? YGPositionTypeAbsolute : YGPositionTypeRelative
        );
        setPosition(node, YGEdgeLeft, item.left);
        setPosition(node, YGEdgeTop, item.top);
        setPosition(node, YGEdgeRight, item.right);
        setPosition(node, YGEdgeBottom, item.bottom);
        YGNodeStyleSetMargin(node, YGEdgeLeft, spacing(item.margin.left));
        YGNodeStyleSetMargin(node, YGEdgeTop, spacing(item.margin.top));
        YGNodeStyleSetMargin(node, YGEdgeRight, spacing(item.margin.right));
        YGNodeStyleSetMargin(node, YGEdgeBottom, spacing(item.margin.bottom));
        YGNodeStyleSetAlignSelf(node, toYoga(item.alignSelf));
        YGNodeStyleSetFlexGrow(node, item.flexGrow);
        YGNodeStyleSetFlexShrink(node, item.flexShrink);
        setLength(
            node, item.flexBasis, YGNodeStyleSetFlexBasis, YGNodeStyleSetFlexBasisPercent, YGNodeStyleSetFlexBasisAuto
        );
        setLength(node, item.width, YGNodeStyleSetWidth, YGNodeStyleSetWidthPercent, YGNodeStyleSetWidthAuto);
        setLength(node, item.height, YGNodeStyleSetHeight, YGNodeStyleSetHeightPercent, YGNodeStyleSetHeightAuto);
        setLength(node, item.minWidth, YGNodeStyleSetMinWidth, YGNodeStyleSetMinWidthPercent, [](YGNodeRef each) {
            YGNodeStyleSetMinWidth(each, YGUndefined);
        });
        setLength(node, item.minHeight, YGNodeStyleSetMinHeight, YGNodeStyleSetMinHeightPercent, [](YGNodeRef each) {
            YGNodeStyleSetMinHeight(each, YGUndefined);
        });
        setLength(node, item.maxWidth, YGNodeStyleSetMaxWidth, YGNodeStyleSetMaxWidthPercent, [](YGNodeRef each) {
            YGNodeStyleSetMaxWidth(each, YGUndefined);
        });
        setLength(node, item.maxHeight, YGNodeStyleSetMaxHeight, YGNodeStyleSetMaxHeightPercent, [](YGNodeRef each) {
            YGNodeStyleSetMaxHeight(each, YGUndefined);
        });
    }

    // How a node lays out what is in it. The padding is around the subviews: a view that has a
    // tree apart for them has it on that tree, and none as an item.
    void applyContainer(YGNodeRef node, const LayoutContainerProperties &container, bool padded) {
        YGNodeStyleSetFlexDirection(
            node, container.flexDirection == FlexDirection::Row ? YGFlexDirectionRow : YGFlexDirectionColumn
        );
        YGNodeStyleSetFlexWrap(
            node,
            container.flexWrap == Wrap::Wrap          ? YGWrapWrap
            : container.flexWrap == Wrap::WrapReverse ? YGWrapWrapReverse
                                                      : YGWrapNoWrap
        );
        YGNodeStyleSetJustifyContent(node, toYoga(container.justifyContent));
        YGNodeStyleSetAlignItems(node, toYoga(container.alignItems));
        YGNodeStyleSetAlignContent(node, toYoga(container.alignContent));
        const EdgeInsets padding = padded ? container.padding : EdgeInsets();
        YGNodeStyleSetPadding(node, YGEdgeLeft, spacing(padding.left));
        YGNodeStyleSetPadding(node, YGEdgeTop, spacing(padding.top));
        YGNodeStyleSetPadding(node, YGEdgeRight, spacing(padding.right));
        YGNodeStyleSetPadding(node, YGEdgeBottom, spacing(padding.bottom));
        YGNodeStyleSetGap(node, YGGutterColumn, spacing(container.gap));
        YGNodeStyleSetGap(node, YGGutterRow, spacing(container.rowGap));
    }

    // What Yoga takes for the size of an item from what the view asks for. A size a view says is
    // no more than the room; what a container needs for its subviews is as much as it is, as of
    // a container Yoga lays out itself.
    float resolved(float size, float room, YGMeasureMode mode, bool clamps) {
        switch (mode) {
            case YGMeasureModeExactly: return room;
            case YGMeasureModeAtMost: return clamps ? std::min(size, room) : size;
            case YGMeasureModeUndefined: return size;
        }
        return size;
    }

    // The size a tree comes to in the room proposed. "No more than so much" is as much as it
    // takes and — when that is more than the room — what it comes to in exactly the room; of the
    // height it is as much as it takes.
    Size layOut(YGNodeRef root, const LayoutProposal &proposal) {
        using Mode = LayoutProposal::Mode;
        const float height = proposal.heightMode == Mode::Exactly ? proposal.height : YGUndefined;
        const auto in = [root, height](float width) {
            YGNodeCalculateLayout(root, width, height, YGDirectionLTR);
            return Size(YGNodeLayoutGetWidth(root), YGNodeLayoutGetHeight(root));
        };
        Size size = in(proposal.widthMode == Mode::Exactly ? proposal.width : YGUndefined);
        if (proposal.widthMode == Mode::AtMost && size.width > proposal.width) { size = in(proposal.width); }
        return size;
    }

    Rect frameOf(YGNodeConstRef node) {
        return Rect(
            YGNodeLayoutGetLeft(node), YGNodeLayoutGetTop(node), YGNodeLayoutGetWidth(node), YGNodeLayoutGetHeight(node)
        );
    }

    // A node is given back, and what Yoga found for the items under it goes with it: an item
    // keeps what was found for it where it lay (its layout, the basis it was given there) until
    // it changes, and under another node it is laid out anew.
    void discard(YGNodeRef &node) {
        if (node == nullptr) { return; }
        YGNodeRemoveAllChildren(node);
        YGNodeFree(node);
        node = nullptr;
    }

    // The nodes made for one question are given back: the box, and each copy Yoga made on its
    // way. Where it did not go the copies share the nodes of the tree they were made from.
    void discardCopies(YGNodeRef node) {
        for (size_t index = 0; index < YGNodeGetChildCount(node); ++index) {
            const YGNodeRef child = YGNodeGetChild(node, index);
            if (YGNodeGetOwner(child) == node) { discardCopies(child); }
        }
        YGNodeFinalize(node);
    }

} // namespace

// What of it stands on the types of Yoga and on what a view keeps to itself.
struct FlexLayout::Yoga {
    static YGNodeRef itemOf(const View &view) {
        const FlexNodes *nodes = view.m_internal->flex;
        return nodes != nullptr ? nodes->item : nullptr;
    }

    // The size of a view that is one item for Yoga, which asks for it.
    static YGSize
    measure(YGNodeConstRef node, float width, YGMeasureMode widthMode, float height, YGMeasureMode heightMode) {
        const View &view = *static_cast<const View *>(YGNodeGetContext(node));
        ViewInternal &internal = *view.m_internal;
        // Yoga asks for what is inside the padding, a view says how large it is with it.
        const float insetX = YGNodeLayoutGetPadding(node, YGEdgeLeft) + YGNodeLayoutGetPadding(node, YGEdgeRight);
        const float insetY = YGNodeLayoutGetPadding(node, YGEdgeTop) + YGNodeLayoutGetPadding(node, YGEdgeBottom);
        width = widthMode == YGMeasureModeUndefined ? 0.f : width + insetX;
        height = heightMode == YGMeasureModeUndefined ? 0.f : height + insetY;

        const Size size = ViewInternal::asked(view, {fromYoga(widthMode), width, fromYoga(heightMode), height});
        // On its way to whole points a size a view says is not cut; a plain view has none, and
        // shares its edges with its neighbours.
        YGNodeSetNodeType(const_cast<YGNodeRef>(node), internal.keepsWholeSize ? YGNodeTypeText : YGNodeTypeDefault);
        const bool clamps = view.m_subviews.empty() || internal.saysSize || internal.contentBox != nullptr;
        return {
            std::max(0.f, resolved(size.width, width, widthMode, clamps) - insetX),
            std::max(0.f, resolved(size.height, height, heightMode, clamps) - insetY),
        };
    }

    // The items of the subviews are the children of the node, in their order. Yoga takes a list
    // for a change even when it is the same one, so it is given one that differs alone.
    static void setChildren(YGNodeRef host, View &view) {
        std::vector<YGNodeRef> items;
        items.reserve(view.m_subviews.size());
        for (const auto &subview : view.m_subviews) {
            if (itemOf(*subview) == nullptr) {
                subview->m_internal->stale = true; // it has not been on the way of a pass yet
                FlexLayout::sync(*subview);
            }
            items.push_back(itemOf(*subview));
        }
        bool same = YGNodeGetChildCount(host) == items.size();
        for (size_t index = 0; same && index < items.size(); ++index) {
            same = YGNodeGetChild(host, index) == items[index];
        }
        if (same) { return; }
        for (const YGNodeRef item : items) {
            const YGNodeRef owner = YGNodeGetOwner(item);
            if (owner != nullptr && owner != host) { YGNodeRemoveChild(owner, item); }
        }
        YGNodeSetChildren(host, items.data(), items.size());
    }

    // The nodes the view has to have for what it is now, with what was set for it.
    static void refresh(View &view) {
        ViewInternal &internal = *view.m_internal;
        const View *superview = view.m_superview;
        // An item of a Flex container, or the root of a tree.
        const bool wantsItem = superview == nullptr || FlexLayout::places(*superview);
        const bool laysOut = FlexLayout::places(view) && !view.m_subviews.empty();
        const bool joined = wantsItem && laysOut && !internal.saysSize && internal.contentBox == nullptr;
        const bool wantsContent = laysOut && !joined;
        // Laid out by itself where it was laid out with the view above, or the other way round,
        // the subviews are placed anew — in a view of the same size too.
        if (joined != internal.isJoined) { internal.wasArranged = false; }
        internal.isJoined = joined;
        if (internal.flex == nullptr) {
            if (!wantsItem && !wantsContent) { return; }
            internal.flex = new FlexNodes();
        }
        FlexNodes &nodes = *internal.flex;

        if (!wantsContent) { discard(nodes.content); }
        if (wantsContent && nodes.content == nullptr) {
            nodes.content = YGNodeNew();
            YGNodeSetContext(nodes.content, &view);
        }
        if (!wantsItem && nodes.item != nullptr) {
            FlexLayout::unlink(view);
            discard(nodes.item);
        }
        if (wantsItem && nodes.item == nullptr) {
            nodes.item = YGNodeNew();
            YGNodeSetContext(nodes.item, &view);
        }

        if (nodes.item != nullptr) {
            // One item for Yoga, which asks the view for its size, unless its subviews are laid
            // out here together with it.
            const bool leaf = !joined;
            if (leaf != YGNodeHasMeasureFunc(nodes.item)) {
                if (leaf) { YGNodeRemoveAllChildren(nodes.item); }
                YGNodeSetMeasureFunc(nodes.item, leaf ? measure : nullptr);
            }
            applyItem(nodes.item, internal.properties.item);
            applyContainer(
                nodes.item, internal.properties.container, nodes.content == nullptr && internal.contentBox == nullptr
            );
        }
        if (nodes.content != nullptr) {
            // Its own size is on whole points and never less than what is in it takes
            // (YGNodeTypeText): a text is not cut for a part of a point. The box of a scroll view
            // is as long as it comes to.
            YGNodeSetNodeType(nodes.content, internal.contentBox != nullptr ? YGNodeTypeDefault : YGNodeTypeText);
            applyContainer(nodes.content, internal.properties.container, true);
        }
        if (const YGNodeRef host = joined ? nodes.item : nodes.content) { setChildren(host, view); }
    }
};

const std::shared_ptr<LayoutStrategy> &FlexLayout::shared() {
    static const auto *layout = new std::shared_ptr<LayoutStrategy>(std::make_shared<FlexLayout>());
    return *layout;
}

bool FlexLayout::places(const View &view) {
    return view.m_internal->childLayout.kind() == ChildLayout::Kind::Flex;
}

LayoutFlow FlexLayout::flow(const LayoutContainerProperties &container) const {
    if (container.flexWrap != Wrap::NoWrap) { return LayoutFlow::None; }
    return container.flexDirection == FlexDirection::Row ? LayoutFlow::Horizontal : LayoutFlow::Vertical;
}

void FlexLayout::sync(View &view) {
    ViewInternal &internal = *view.m_internal;
    if (internal.stale) {
        internal.stale = false;
        Yoga::refresh(view);
    }
    const YGNodeRef item = Yoga::itemOf(view);
    const bool isAsked = item != nullptr && YGNodeHasMeasureFunc(item);
    // On its way to whole points a size a view says is not cut (YGNodeTypeText): Yoga does not
    // ask a view whose size is set, so it is told here as well.
    if (isAsked) { YGNodeSetNodeType(item, internal.keepsWholeSize ? YGNodeTypeText : YGNodeTypeDefault); }
    if (internal.measureStale) {
        internal.measureStale = false;
        // What the view asks for may be another size: Yoga asks again.
        if (isAsked) { YGNodeMarkDirty(item); }
    }
}

Rect FlexLayout::placeRoot(View &view) {
    const YGNodeRef item = Yoga::itemOf(view);
    if (item == nullptr) { return view.m_frame; }
    YGNodeCalculateLayout(item, YGUndefined, YGUndefined, YGDirectionLTR);
    return frameOf(item);
}

void FlexLayout::unlink(View &view) {
    const YGNodeRef item = Yoga::itemOf(view);
    if (item == nullptr) { return; }
    if (const YGNodeRef owner = YGNodeGetOwner(item)) { YGNodeRemoveChild(owner, item); }
}

void FlexLayout::release(ViewInternal &internal) {
    if (internal.flex == nullptr) { return; }
    discard(internal.flex->content);
    discard(internal.flex->item);
    delete internal.flex;
    internal.flex = nullptr;
}

void FlexLayout::takeFrames(View &view, bool all) {
    for (const auto &subview : view.m_subviews) {
        // Yoga marks a node it gives a frame, and what it did not come to lies as it did: where
        // little changed few frames are taken. They are on whole points as Yoga gives them.
        const YGNodeRef item = Yoga::itemOf(*subview);
        if (item == nullptr || !(all || YGNodeGetHasNewLayout(item))) { continue; }
        YGNodeSetHasNewLayout(item, false);
        ViewInternal &internal = *subview->m_internal;
        internal.pending = frameOf(item);
        internal.hasPending = true;
    }
}

Size FlexLayout::measure(const LayoutProposal &proposal, LayoutContext &context) {
    const View &view = context.m_container;
    const ViewInternal &internal = *view.m_internal;
    // What the pass asks before it places the content of a scroll view is found in the tree
    // that gives the frames: that is the way the tree is calculated (ViewInternal::boxRoom), and
    // the frames are there with the answer.
    if (context.m_placing && internal.flex != nullptr && internal.flex->content != nullptr) {
        return layOut(internal.flex->content, proposal);
    }
    // Any other size is found in nodes made for the question: a box with a copy of each item, which
    // Yoga copies further down as far as it goes (YGNodeClone) — what it found for a node before
    // comes along, so a text is not measured anew. A tree that gives frames is calculated in one
    // way alone, in the size its view has: Yoga keeps what it finds for an item until the item
    // changes (the basis it gave it), and a size that was only asked about would change the
    // frames that come after it.
    const YGNodeRef box = YGNodeNew();
    // As the node the subviews lie under: on whole points and never less than they take, and of
    // a scroll view as long as it comes to.
    YGNodeSetNodeType(box, internal.contentBox != nullptr ? YGNodeTypeDefault : YGNodeTypeText);
    applyContainer(box, internal.properties.container, true);
    size_t index = 0;
    for (const auto &subview : view.m_subviews) {
        if (const YGNodeRef item = Yoga::itemOf(*subview)) { YGNodeInsertChild(box, YGNodeClone(item), index++); }
    }
    const Size size = layOut(box, proposal);
    discardCopies(box);
    return size;
}

LayoutResult FlexLayout::arrange(const Rect &bounds, LayoutContext &context) {
    const View &view = context.m_container;
    const ViewInternal &internal = *view.m_internal;
    LayoutResult result;
    // Subviews laid out with the view above are not asked for here (takeFrames): the frames
    // are those of the tree a view has for its subviews alone.
    const YGNodeRef content = internal.flex != nullptr ? internal.flex->content : nullptr;
    if (content == nullptr) { return result; }
    const LayoutProposal room = ViewInternal::boxRoom(view, bounds.size);
    const Size laidOut = layOut(content, room);
    // A box longer than what is in it takes — a scroll view longer than its content: laid out
    // once more as no shorter than the box, what grows fills it.
    if (laidOut.width < bounds.size.width || laidOut.height < bounds.size.height) {
        YGNodeStyleSetMinWidth(content, bounds.size.width);
        YGNodeStyleSetMinHeight(content, bounds.size.height);
        layOut(content, room);
        YGNodeStyleSetMinWidth(content, YGUndefined);
        YGNodeStyleSetMinHeight(content, YGUndefined);
    }
    result.frames.reserve(view.m_subviews.size());
    for (const auto &subview : view.m_subviews) {
        const YGNodeRef item = Yoga::itemOf(*subview);
        if (item != nullptr && YGNodeGetOwner(item) == content) {
            result.frames.push_back({subview->m_internal->id, frameOf(item)});
        }
    }
    return result;
}

} // namespace PandaUI
