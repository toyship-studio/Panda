#pragma once

#include "PandaUI/Core/Base.hpp"

#include <yoga/Yoga.h>

#include <optional>

namespace PandaUI {

class Context;
class View;

// What a view is for the layout: its nodes of Yoga.
struct ViewInternal {
    YGNodeRef ref = nullptr;
    // The box the subviews are laid out in when it is not the view itself: of a scroll view a node
    // inside its own, larger than it when there is something to scroll; of a view with subviews
    // that says its own size (saysSize) the root of a tree apart. Null of any other view.
    YGNodeRef content = nullptr;
    // The view has subviews and says its own size (View::sizeThatFits). Yoga asks a node without
    // children alone for its size, so for the layout around it the view is one: its subviews are
    // laid out in the content, in the size the view got.
    bool saysSize = false;
    // Whether a view with subviews says its size has been found out (View::askForSize).
    bool sizeIsKnown = false;
    // While the view is asked for its size (View::sizeThatFits), the room it was asked about: what
    // a text says of itself (intrinsicContentSize) is higher where it is narrower. 0 — without end.
    Size room;
    // It is the layout that asks: the base class passes on what the view says, and the layout finds
    // out the rest itself — it knows which of the two directions is settled.
    bool isAsked = false;
    // While it is found out whether the view says its size: what its subviews are said to need.
    std::optional<Size> assumed;
    // View::setCenter: the layout leaves the middle of the view at this point of its superview.
    bool centered = false;
    float centerX = 0.f, centerY = 0.f;

    YGNodeRef container() const {
        return content != nullptr ? content : ref;
    }

    // The origin that leaves the middle of a view of this size at its center, on whole points as
    // every frame of the layout is.
    Point centeredOrigin(Size size) const;
    // Takes the subviews of the view, and how they are laid out, into a content of their own.
    void separateContent();
    // The size of that content: the one given, and what the subviews need where it is undefined.
    Size contentSize(float width, float height) const;
    // The size of a view that says `said` in a room — 0, without end: where it says nothing, what
    // its subviews need. They are laid out in nodes made for it: the layout in force stays.
    Size fittingSize(Size said, Size room) const;
    // The size of a view that is a leaf for the layout, which asks for it.
    static YGSize
    measure(YGNodeConstRef node, float width, YGMeasureMode widthMode, float height, YGMeasureMode heightMode);

    // For a view that shows a text: the room it is asked about, and the window whose fonts and
    // text scale it is measured with — the one the view is in; of a view in none, the one being
    // updated or the first there is: a label says its size before it is added anywhere. Null —
    // there is no window.
    static Size roomOf(const View &view);
    static Context *textContext(const View &view);
};

} // namespace PandaUI
