#pragma once

#include "PandaUI/Core/Base.hpp"

namespace PandaUI {

class View;

enum class Display {
    Flex,
    None,
};

enum class PositionType {
    Relative,
    Absolute,
};

enum class FlexDirection {
    Column,
    Row,
};

// Whether the children of a row or column flow onto the next line when they do not fit.
enum class Wrap {
    NoWrap,
    Wrap,
    WrapReverse,
};

enum class Align {
    Auto,
    Start,
    Center,
    End,
    Stretch,
};

enum class Justify {
    Start,
    Center,
    End,
    SpaceBetween,
    SpaceAround,
    SpaceEvenly,
};

enum class Edge {
    Left,
    Top,
    Right,
    Bottom,
    Horizontal,
    Vertical,
    All,
};

// A length of a view: so many points, a share of its container, or whatever its content takes. A
// number is points: `layout().setWidth(100.f)`.
struct Length {
    enum class Unit {
        Auto,
        Points,
        Percent,
    };

    Unit unit;
    float value;

    Length()
        : unit(Unit::Auto)
        , value(0.f) {}
    Length(float points)
        : unit(Unit::Points)
        , value(points) {}
    Length(Unit unit, float value)
        : unit(unit)
        , value(value) {}

    static Length autoValue();
    static Length points(float value);
    static Length percent(float value); // 0..100

    bool operator==(const Length &other) const {
        return unit == other.unit && value == other.value;
    }
    bool operator!=(const Length &other) const {
        return !(*this == other);
    }
};

// How the layout places a view and its subviews: flexbox, as CSS has it. What is set can be read
// back; setting what is there already asks for no layout pass. An edge that names several
// (Horizontal, Vertical, All) sets each of them, and what is set last is in force.
class Layout {
public:
    explicit Layout(View *view);

    /* ------------------------------ The view in its container ------------------------------ */

    void setDisplay(Display display);
    Display getDisplay() const;
    void setPositionType(PositionType positionType);
    PositionType getPositionType() const;
    // How far the edges of the view are from those of its container — of an absolute one; a
    // relative one is moved from its place by it.
    void setPosition(Edge edge, Length position);
    Length getPosition(Edge edge) const; // of a single edge
    void setInsets(EdgeInsets insets);   // the four of them, in points
    void setMargin(float margin);
    void setMargin(Edge edge, float margin);
    void setMargin(EdgeInsets insets);
    EdgeInsets getMargin() const;
    void setAlignSelf(Align align);
    Align getAlignSelf() const;
    // The share of the free room the view takes, and of the lack of it.
    void setFlexGrow(float flexGrow);
    float getFlexGrow() const;
    void setFlexShrink(float flexShrink);
    float getFlexShrink() const;
    // The size along the container before the free room is shared; auto — of the content, or the
    // width or the height that is set.
    void setFlexBasis(Length basis);
    Length getFlexBasis() const;

    /* ------------------------------ Its size ------------------------------ */

    void setWidth(Length width);
    Length getWidth() const;
    void setHeight(Length height);
    Length getHeight() const;
    void setSize(Size size); // both, in points
    void setMinWidth(Length width);
    Length getMinWidth() const;
    void setMinHeight(Length height);
    Length getMinHeight() const;
    void setMaxWidth(Length width);
    Length getMaxWidth() const;
    void setMaxHeight(Length height);
    Length getMaxHeight() const;

    /* ------------------------------ Its subviews ------------------------------ */

    // Of a scroll view: how its content is laid out, in an area that is as large as the subviews
    // need and no smaller than the view.

    void setFlexDirection(FlexDirection direction);
    FlexDirection getFlexDirection() const;
    void setFlexWrap(Wrap wrap);
    Wrap getFlexWrap() const;
    void setJustifyContent(Justify justify);
    Justify getJustifyContent() const;
    void setAlignItems(Align align);
    Align getAlignItems() const;
    // Where the lines of a wrapping container stand across it when it is larger than they are
    // (a row with a minimum height): Start by default, Center keeps a single line in the middle.
    void setAlignContent(Align align);
    Align getAlignContent() const;
    void setPadding(float padding);
    void setPadding(Edge edge, float padding);
    void setPadding(EdgeInsets insets);
    EdgeInsets getPadding() const;
    // Between the subviews, and between the lines of a wrapping container.
    void setGap(float gap);
    float getGap() const;
    // The gap between the lines of a wrapping row (and between the children of a column), when
    // it differs from the gap along the row.
    void setRowGap(float gap);
    float getRowGap() const;

private:
    struct Style;

    View *m_view;
};

} // namespace PandaUI
