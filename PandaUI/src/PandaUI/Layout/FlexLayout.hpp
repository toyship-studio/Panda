#pragma once

#include "PandaUI/Layout/LayoutStrategy.hpp"

namespace PandaUI {

class View;
struct ViewInternal;

// Flexbox, by Yoga: the layout of ChildLayout::flex(), the one a view has unless another is
// chosen. Nothing but this class and its file knows Yoga — its nodes, its styles, its
// calculation.
//
// It keeps nothing of its own: the nodes are with the views (FlexNodes), so one object places
// the subviews of every view. A Flex container that lies in a Flex container is laid out in one
// calculation with it — Yoga has both as one tree, as flexbox means it. A container the layout
// around takes for one item — it lies in a container of another layout or in none, it says its
// own size, its subviews have a box of their own — has a tree apart for its subviews, laid out
// in the size the container got.
class FlexLayout final : public LayoutStrategy {
public:
    static const std::shared_ptr<LayoutStrategy> &shared();
    // The subviews of the view are placed by it.
    static bool places(const View &view);

    Size measure(const LayoutProposal &proposal, LayoutContext &context) override;
    LayoutResult arrange(const Rect &bounds, LayoutContext &context) override;
    LayoutFlow flow(const LayoutContainerProperties &container) const override;

    // The nodes of a view come to be what the view is now (ViewInternal::stale, measureStale).
    static void sync(View &view);
    // A view that lies in no other: its frame, by what layout() says of it. What is laid out in
    // one calculation with it is calculated.
    static Rect placeRoot(View &view);
    // The subviews of a view laid out in one calculation with the view above take the frames it
    // gave them: all of them, or those it gave anew since they were taken last.
    static void takeFrames(View &view, bool all);
    // The view leaves the one it lies in.
    static void unlink(View &view);
    // The view is gone.
    static void release(ViewInternal &internal);

private:
    struct Yoga;
};

} // namespace PandaUI
