#pragma once

#include "PandaUI/Core/Base.hpp"

namespace PandaUI {

class View;
struct ViewInternal;

enum class Display {
    Flex,
    None,
};

enum class PositionType {
    Relative,
    Absolute,
};

// What a container is to the layout when its content is longer than itself: Visible — the content
// is squeezed into it (or sticks out); Scroll — the content is measured at its whole length along
// the main axis, and the container takes as much of it as it is given room for (a scroll view that
// sizes to its content).
enum class Overflow {
    Visible,
    Scroll,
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

struct Length {
    enum class Unit {
        Auto,
        Points,
        Percent,
    };

    Unit unit;
    float value;

    static Length autoValue();
    static Length points(float value);
    static Length percent(float value);
};

class Layout {
public:
    explicit Layout(View *view);

    void setDisplay(Display display);
    void setPositionType(PositionType positionType);
    void setOverflow(Overflow overflow);
    void setFlexDirection(FlexDirection direction);
    void setFlexWrap(Wrap wrap);
    void setJustifyContent(Justify justify);
    void setAlignItems(Align align);
    void setAlignSelf(Align align);
    // Where the lines of a wrapping container stand across it when it is larger than they are
    // (a row with a minimum height): Start by default, Center keeps a single line in the middle.
    void setAlignContent(Align align);

    void setWidth(Length width);
    void setHeight(Length height);
    void setSize(Size size);
    void setMinWidth(Length width);
    void setMinHeight(Length height);
    void setMaxWidth(Length width);
    void setMaxHeight(Length height);

    void setPadding(float padding);
    void setPadding(Edge edge, float padding);
    void setMargin(float margin);
    void setMargin(Edge edge, float margin);
    void setPosition(Edge edge, Length position);
    void setInsets(EdgeInsets insets);
    void setGap(float gap);
    // The gap between the lines of a wrapping row (and between the children of a column), when
    // it differs from the gap along the row.
    void setRowGap(float gap);

    void setFlexGrow(float flexGrow);
    void setFlexBasis(float basis); // base size before free space is distributed (points)
    void setFlexBasisAuto();        // back to the size of the content (the default)
    float computedPadding(Edge edge) const; // computed padding after layout (specific edges only)
    void setFlexShrink(float flexShrink);

private:
    ViewInternal *internal() const;
    void markDirty();

    View *m_view;
};

} // namespace PandaUI
