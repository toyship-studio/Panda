#include "PandaUI/Layout/Layout.hpp"

#include "PandaUI/Core/View.hpp"
#include "PandaUI/Core/ViewInternal.hpp"

#include <yoga/Yoga.h>

#include <cassert>
#include <cmath>

namespace PandaUI {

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

    Align fromYoga(YGAlign align) {
        switch (align) {
            case YGAlignFlexStart: return Align::Start;
            case YGAlignCenter: return Align::Center;
            case YGAlignFlexEnd: return Align::End;
            case YGAlignStretch: return Align::Stretch;
            default: return Align::Auto;
        }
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

    Justify fromYoga(YGJustify justify) {
        switch (justify) {
            case YGJustifyCenter: return Justify::Center;
            case YGJustifyFlexEnd: return Justify::End;
            case YGJustifySpaceBetween: return Justify::SpaceBetween;
            case YGJustifySpaceAround: return Justify::SpaceAround;
            case YGJustifySpaceEvenly: return Justify::SpaceEvenly;
            default: return Justify::Start;
        }
    }

    Length fromYoga(YGValue value) {
        switch (value.unit) {
            case YGUnitPoint: return Length::points(value.value);
            case YGUnitPercent: return Length::percent(value.value);
            default: return Length::autoValue();
        }
    }

    // The points of a style of an edge or a gap; what is not set is nothing.
    float pointsOf(float value) {
        return std::isnan(value) ? 0.f : value;
    }
    float pointsOf(YGValue value) {
        return value.unit == YGUnitPoint ? pointsOf(value.value) : 0.f;
    }

    // An edge that names several is each of them: a value is kept for the four edges alone, and
    // the one set last is the one in force.
    template<typename Set>
    void forEdges(Edge edge, Set set) {
        const bool all = edge == Edge::All;
        const bool horizontal = all || edge == Edge::Horizontal;
        const bool vertical = all || edge == Edge::Vertical;
        if (horizontal || edge == Edge::Left) { set(YGEdgeLeft); }
        if (vertical || edge == Edge::Top) { set(YGEdgeTop); }
        if (horizontal || edge == Edge::Right) { set(YGEdgeRight); }
        if (vertical || edge == Edge::Bottom) { set(YGEdgeBottom); }
    }

    // Of the edges of a composite one there is no single value.
    YGEdge singleEdge(Edge edge) {
        switch (edge) {
            case Edge::Left: return YGEdgeLeft;
            case Edge::Top: return YGEdgeTop;
            case Edge::Right: return YGEdgeRight;
            case Edge::Bottom: return YGEdgeBottom;
            case Edge::Horizontal:
            case Edge::Vertical:
            case Edge::All: break;
        }
        return YGEdgeAll;
    }

    EdgeInsets insetsOf(YGNodeRef node, YGValue (*get)(YGNodeConstRef, YGEdge)) {
        return EdgeInsets(
            pointsOf(get(node, YGEdgeTop)),
            pointsOf(get(node, YGEdgeLeft)),
            pointsOf(get(node, YGEdgeBottom)),
            pointsOf(get(node, YGEdgeRight))
        );
    }

    void setInsetsOf(YGNodeRef node, void (*set)(YGNodeRef, YGEdge, float), EdgeInsets insets) {
        set(node, YGEdgeTop, insets.top);
        set(node, YGEdgeLeft, insets.left);
        set(node, YGEdgeBottom, insets.bottom);
        set(node, YGEdgeRight, insets.right);
    }

} // namespace

Length Length::autoValue() {
    return {Unit::Auto, 0.f};
}

Length Length::points(float value) {
    return {Unit::Points, value};
}

Length Length::percent(float value) {
    assert((value >= 0.f && value <= 100.f) && "Percent values should be between 0 and 100");
    return {Unit::Percent, value};
}

Layout::Layout(View *view)
    : m_view(view) {}

// The style of the view's node: Yoga keeps it, and it is read and changed there.
struct Layout::Style {
    static YGNodeRef of(const Layout &layout) {
        return layout.m_view->m_internal->ref;
    }

    // Of the box its subviews are laid out in: the view itself, or the content of a scroll view.
    static YGNodeRef ofContainer(const Layout &layout) {
        return layout.m_view->m_internal->container();
    }

    template<typename Change>
    static void change(Layout &layout, Change change) {
        apply(layout, of(layout), change);
    }

    template<typename Change>
    static void changeContainer(Layout &layout, Change change) {
        apply(layout, ofContainer(layout), change);
    }

    template<typename Change>
    static void apply(Layout &layout, YGNodeRef node, Change change) {
        change(node);
        // Yoga marks the node when the value is another one: what is set again asks for no pass.
        if (YGNodeIsDirty(node)) { layout.m_view->setNeedsLayout(); }
    }

    // A length, by the three functions Yoga is given one with.
    static void change(
        Layout &layout,
        Length length,
        void (*points)(YGNodeRef, float),
        void (*percent)(YGNodeRef, float),
        void (*automatic)(YGNodeRef)
    ) {
        change(layout, [&](YGNodeRef node) {
            switch (length.unit) {
                case Length::Unit::Auto: automatic(node); break;
                case Length::Unit::Points: points(node, length.value); break;
                case Length::Unit::Percent: percent(node, length.value); break;
            }
        });
    }
};

/* ------------------------------ The view in its container ------------------------------ */

void Layout::setDisplay(Display display) {
    Style::change(*this, [&](YGNodeRef node) {
        YGNodeStyleSetDisplay(node, display == Display::Flex ? YGDisplayFlex : YGDisplayNone);
    });
}

Display Layout::getDisplay() const {
    return YGNodeStyleGetDisplay(Style::of(*this)) == YGDisplayNone ? Display::None : Display::Flex;
}

void Layout::setPositionType(PositionType positionType) {
    Style::change(*this, [&](YGNodeRef node) {
        YGNodeStyleSetPositionType(
            node, positionType == PositionType::Absolute ? YGPositionTypeAbsolute : YGPositionTypeRelative
        );
    });
}

PositionType Layout::getPositionType() const {
    return YGNodeStyleGetPositionType(Style::of(*this)) == YGPositionTypeAbsolute ? PositionType::Absolute
                                                                                  : PositionType::Relative;
}

void Layout::setPosition(Edge edge, Length position) {
    Style::change(*this, [&](YGNodeRef node) {
        forEdges(edge, [&](YGEdge one) {
            switch (position.unit) {
                case Length::Unit::Auto: YGNodeStyleSetPosition(node, one, YGUndefined); break;
                case Length::Unit::Points: YGNodeStyleSetPosition(node, one, position.value); break;
                case Length::Unit::Percent: YGNodeStyleSetPositionPercent(node, one, position.value); break;
            }
        });
    });
}

Length Layout::getPosition(Edge edge) const {
    const YGEdge one = singleEdge(edge);
    return one != YGEdgeAll ? fromYoga(YGNodeStyleGetPosition(Style::of(*this), one)) : Length::autoValue();
}

void Layout::setInsets(EdgeInsets insets) {
    Style::change(*this, [&](YGNodeRef node) { setInsetsOf(node, YGNodeStyleSetPosition, insets); });
}

void Layout::setMargin(float margin) {
    setMargin(Edge::All, margin);
}

void Layout::setMargin(Edge edge, float margin) {
    Style::change(*this, [&](YGNodeRef node) {
        forEdges(edge, [&](YGEdge one) { YGNodeStyleSetMargin(node, one, margin); });
    });
}

void Layout::setMargin(EdgeInsets insets) {
    Style::change(*this, [&](YGNodeRef node) { setInsetsOf(node, YGNodeStyleSetMargin, insets); });
}

EdgeInsets Layout::getMargin() const {
    return insetsOf(Style::of(*this), YGNodeStyleGetMargin);
}

void Layout::setAlignSelf(Align align) {
    Style::change(*this, [&](YGNodeRef node) { YGNodeStyleSetAlignSelf(node, toYoga(align)); });
}

Align Layout::getAlignSelf() const {
    return fromYoga(YGNodeStyleGetAlignSelf(Style::of(*this)));
}

void Layout::setFlexGrow(float flexGrow) {
    Style::change(*this, [&](YGNodeRef node) { YGNodeStyleSetFlexGrow(node, flexGrow); });
}

float Layout::getFlexGrow() const {
    return YGNodeStyleGetFlexGrow(Style::of(*this));
}

void Layout::setFlexShrink(float flexShrink) {
    Style::change(*this, [&](YGNodeRef node) { YGNodeStyleSetFlexShrink(node, flexShrink); });
}

float Layout::getFlexShrink() const {
    return YGNodeStyleGetFlexShrink(Style::of(*this));
}

void Layout::setFlexBasis(Length basis) {
    Style::change(*this, basis, YGNodeStyleSetFlexBasis, YGNodeStyleSetFlexBasisPercent, YGNodeStyleSetFlexBasisAuto);
}

Length Layout::getFlexBasis() const {
    return fromYoga(YGNodeStyleGetFlexBasis(Style::of(*this)));
}

/* ------------------------------ Its size ------------------------------ */

void Layout::setWidth(Length width) {
    Style::change(*this, width, YGNodeStyleSetWidth, YGNodeStyleSetWidthPercent, YGNodeStyleSetWidthAuto);
}

Length Layout::getWidth() const {
    return fromYoga(YGNodeStyleGetWidth(Style::of(*this)));
}

void Layout::setHeight(Length height) {
    Style::change(*this, height, YGNodeStyleSetHeight, YGNodeStyleSetHeightPercent, YGNodeStyleSetHeightAuto);
}

Length Layout::getHeight() const {
    return fromYoga(YGNodeStyleGetHeight(Style::of(*this)));
}

void Layout::setSize(Size size) {
    setWidth(Length::points(size.width));
    setHeight(Length::points(size.height));
}

void Layout::setMinWidth(Length width) {
    Style::change(*this, width, YGNodeStyleSetMinWidth, YGNodeStyleSetMinWidthPercent, [](YGNodeRef node) {
        YGNodeStyleSetMinWidth(node, YGUndefined);
    });
}

Length Layout::getMinWidth() const {
    return fromYoga(YGNodeStyleGetMinWidth(Style::of(*this)));
}

void Layout::setMinHeight(Length height) {
    Style::change(*this, height, YGNodeStyleSetMinHeight, YGNodeStyleSetMinHeightPercent, [](YGNodeRef node) {
        YGNodeStyleSetMinHeight(node, YGUndefined);
    });
}

Length Layout::getMinHeight() const {
    return fromYoga(YGNodeStyleGetMinHeight(Style::of(*this)));
}

void Layout::setMaxWidth(Length width) {
    Style::change(*this, width, YGNodeStyleSetMaxWidth, YGNodeStyleSetMaxWidthPercent, [](YGNodeRef node) {
        YGNodeStyleSetMaxWidth(node, YGUndefined);
    });
}

Length Layout::getMaxWidth() const {
    return fromYoga(YGNodeStyleGetMaxWidth(Style::of(*this)));
}

void Layout::setMaxHeight(Length height) {
    Style::change(*this, height, YGNodeStyleSetMaxHeight, YGNodeStyleSetMaxHeightPercent, [](YGNodeRef node) {
        YGNodeStyleSetMaxHeight(node, YGUndefined);
    });
}

Length Layout::getMaxHeight() const {
    return fromYoga(YGNodeStyleGetMaxHeight(Style::of(*this)));
}

/* ------------------------------ Its subviews ------------------------------ */

void Layout::setFlexDirection(FlexDirection direction) {
    Style::changeContainer(*this, [&](YGNodeRef node) {
        YGNodeStyleSetFlexDirection(node, direction == FlexDirection::Row ? YGFlexDirectionRow : YGFlexDirectionColumn);
    });
}

FlexDirection Layout::getFlexDirection() const {
    return YGNodeStyleGetFlexDirection(Style::ofContainer(*this)) == YGFlexDirectionRow ? FlexDirection::Row
                                                                                        : FlexDirection::Column;
}

void Layout::setFlexWrap(Wrap wrap) {
    Style::changeContainer(*this, [&](YGNodeRef node) {
        YGNodeStyleSetFlexWrap(
            node,
            wrap == Wrap::Wrap          ? YGWrapWrap
            : wrap == Wrap::WrapReverse ? YGWrapWrapReverse
                                        : YGWrapNoWrap
        );
    });
}

Wrap Layout::getFlexWrap() const {
    const YGWrap wrap = YGNodeStyleGetFlexWrap(Style::ofContainer(*this));
    return wrap == YGWrapWrap ? Wrap::Wrap : wrap == YGWrapWrapReverse ? Wrap::WrapReverse : Wrap::NoWrap;
}

void Layout::setJustifyContent(Justify justify) {
    Style::changeContainer(*this, [&](YGNodeRef node) { YGNodeStyleSetJustifyContent(node, toYoga(justify)); });
}

Justify Layout::getJustifyContent() const {
    return fromYoga(YGNodeStyleGetJustifyContent(Style::ofContainer(*this)));
}

void Layout::setAlignItems(Align align) {
    Style::changeContainer(*this, [&](YGNodeRef node) { YGNodeStyleSetAlignItems(node, toYoga(align)); });
}

Align Layout::getAlignItems() const {
    return fromYoga(YGNodeStyleGetAlignItems(Style::ofContainer(*this)));
}

void Layout::setAlignContent(Align align) {
    Style::changeContainer(*this, [&](YGNodeRef node) { YGNodeStyleSetAlignContent(node, toYoga(align)); });
}

Align Layout::getAlignContent() const {
    return fromYoga(YGNodeStyleGetAlignContent(Style::ofContainer(*this)));
}

void Layout::setPadding(float padding) {
    setPadding(Edge::All, padding);
}

void Layout::setPadding(Edge edge, float padding) {
    Style::changeContainer(*this, [&](YGNodeRef node) {
        forEdges(edge, [&](YGEdge one) { YGNodeStyleSetPadding(node, one, padding); });
    });
}

void Layout::setPadding(EdgeInsets insets) {
    Style::changeContainer(*this, [&](YGNodeRef node) { setInsetsOf(node, YGNodeStyleSetPadding, insets); });
}

EdgeInsets Layout::getPadding() const {
    return insetsOf(Style::ofContainer(*this), YGNodeStyleGetPadding);
}

void Layout::setGap(float gap) {
    Style::changeContainer(*this, [&](YGNodeRef node) {
        YGNodeStyleSetGap(node, YGGutterColumn, gap);
        YGNodeStyleSetGap(node, YGGutterRow, gap);
    });
}

float Layout::getGap() const {
    return pointsOf(YGNodeStyleGetGap(Style::ofContainer(*this), YGGutterColumn));
}

void Layout::setRowGap(float gap) {
    Style::changeContainer(*this, [&](YGNodeRef node) { YGNodeStyleSetGap(node, YGGutterRow, gap); });
}

float Layout::getRowGap() const {
    return pointsOf(YGNodeStyleGetGap(Style::ofContainer(*this), YGGutterRow));
}

} // namespace PandaUI
