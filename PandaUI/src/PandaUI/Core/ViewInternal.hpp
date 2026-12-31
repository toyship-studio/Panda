#pragma once

#include "PandaUI/Core/Base.hpp"
#include "PandaUI/Layout/LayoutStrategy.hpp"

#include <memory>
#include <optional>

namespace PandaUI {

class Context;
class View;
struct FlexNodes;
struct TransactionState;
using TransactionRef = std::shared_ptr<TransactionState>;

// What a view is for the layout: what was set for it, the layout chosen for its subviews, and
// the pass that gives the views their frames (Layout/LayoutPass.cpp).
//
// The view a container lies in gives the container its frame; the layout of the container
// (ChildLayout) gives their frames to what is in it. A pass goes down the views once: a
// container gets its frame, its layout is asked for those of its subviews, they are taken all
// together or — when the layout cannot give them — not at all, and the pass goes on into each
// subview.
struct ViewInternal {
    ViewInternal();
    ~ViewInternal();

    const LayoutID id;
    LayoutProperties properties;
    ChildLayout childLayout;
    // Why the last layout of the subviews gave no frames; none — it gave them.
    std::unique_ptr<LayoutDiagnostic> diagnostic;
    // The nodes the Flex layout keeps for the view (Layout/FlexLayout.cpp); none until it has any.
    FlexNodes *flex = nullptr;

    /* ------------------------------ What the layout has not seen yet ------------------------------ */

    // Something of the view itself is another thing: its properties, its subviews, the layout
    // chosen for them, whether it says its size.
    bool stale = true;
    // The size the view asks for may be another one: something of it or of anything in it is.
    // Set on the view and on every view above it.
    bool measureStale = true;

    /* ------------------------------ The size it says ------------------------------ */

    // The view has subviews and says its own size (View::sizeThatFits): for the layout around it
    // it is one item, and its subviews are laid out in the size it got.
    bool saysSize = false;
    // Whether a view with subviews says its size has been found out (findOutWhetherItSaysSize).
    bool sizeIsKnown = false;
    // While the view is asked for its size (View::sizeThatFits), the room it was asked about: what
    // a text says of itself (intrinsicContentSize) is higher where it is narrower. 0 — without end.
    Size room;
    // It is the layout that asks: the base class passes on what the view says, and the layout finds
    // out the rest itself — it knows which of the two directions is settled.
    bool isAsked = false;
    // While it is found out whether the view says its size: what its subviews are said to need.
    std::optional<Size> assumed;
    // The view says a size: on its way to whole points no part of a point is cut off it. A plain
    // view shares its edges with its neighbours.
    bool keepsWholeSize = false;

    /* ------------------------------ Where it is put ------------------------------ */

    // View::setCenter: the layout leaves the middle of the view at this point of its superview.
    bool centered = false;
    float centerX = 0.f, centerY = 0.f;
    // The frame a layout gave it in the pass being made, until the pass comes to the view.
    bool hasPending = false;
    Rect pending;

    /* ------------------------------ Its subviews ------------------------------ */

    // The box the subviews are laid out in when it is not the bounds of the view: the content of
    // a scroll view, which says what it is like.
    struct ContentBox {
        // As large as the subviews need the way it grows, and as the view the other way; not
        // automatic — of the size set.
        bool automatic = true;
        Size size;
        bool growsX = false, growsY = true;
        // The view is as long as the content (ScrollView::setSizesToContent): the content counts
        // for the size the view asks for, and is no longer made as long as the view.
        bool inFlow = false;
        // The size the subviews were last laid out in.
        Size laidOut;
    };
    std::unique_ptr<ContentBox> contentBox;
    // The subviews were laid out, when the view was of this size.
    bool wasArranged = false;
    Size arrangedSize;
    // Flex: the subviews are laid out in one calculation with those of the view above, and
    // take their frames from it (FlexLayout::takeFrames).
    bool isJoined = false;

    // The origin that leaves the middle of a view of this size at its center, on whole points as
    // every frame of the layout is.
    Point centeredOrigin(Size size) const;

    /* ------------------------------ The pass ------------------------------ */

    // Something the layout of the view depends on is another thing now: a pass is wanted.
    static void invalidate(View &view);
    // The size it asks for alone.
    static void invalidateSize(View &view);
    // The view leaves the view it lies in: from now on it lies in no other.
    static void detach(View &view);
    // What changed since the layout last saw the view and what is in it is taken in.
    static void prepare(View &view);
    // The frames of a view that lies in no other and of everything in it. With a transaction the
    // views that were shown before go to their frames by its animation.
    static void layOut(View &top, const TransactionRef &transaction);

    // The size a view asks for as an item, in the room proposed: what it says, completed by what
    // its subviews need. NO_INTRINSIC_METRIC in a direction it has no word about.
    static Size asked(const View &view, const LayoutProposal &proposal);
    // The size the subviews of a view need, by the layout chosen for them. When it cannot say,
    // the size they have. `placing` — the frames are made in that size next (LayoutContext).
    static Size contentNeeds(const View &view, const LayoutProposal &proposal, bool placing = false);
    // The room the subviews of a view of this size are laid out in. The box of a scroll view is
    // as long as what is in it takes along the way it scrolls, and of the size given across; a
    // box whose size is set by hand, and the subviews of any other view, have exactly the size.
    static LayoutProposal boxRoom(const View &view, Size size);
    // `said`, and where it says nothing what the subviews need in the size the rest comes to: a
    // text that wraps is as high as the width makes it.
    static Size completed(const View &view, Size said, const LayoutProposal &proposal);
    // A frame on whole points, as the layout puts it there.
    static Rect onWholePoints(Rect frame, bool keepsWholeSize);

    // For a view that shows a text: the room it is asked about, and the window whose fonts and
    // text scale it is measured with — the one the view is in; of a view in none, the one being
    // updated or the first there is: a label says its size before it is added anywhere. Null —
    // there is no window.
    static Size roomOf(const View &view);
    static Context *textContext(const View &view);

private:
    static void findOutWhetherItSaysSize(View &view);
    static void place(View &view, bool shown, const TransactionRef &transaction);
    static void arrangeSubviews(View &view, bool needed);
    static Size contentBoxSize(const View &view);
};

} // namespace PandaUI
