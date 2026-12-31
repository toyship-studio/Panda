#pragma once

#include "PandaUI/Core/Base.hpp"

namespace PandaUI {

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

// What the application set for the layout of a view (View::layout), kept as it was set, in the
// types of PandaUI. It is in two parts, for the two things a view is to a layout: an item of the
// container it lies in, and a container of its own subviews. The layout of a container reads the
// first part of each of its items and the second part of the container (LayoutContext::properties)
// and gives them a meaning: the Flex layout the one of CSS; another layout takes of them what it
// has a use for.

// The view in its container.
struct LayoutItemProperties {
    Display display = Display::Flex;
    PositionType positionType = PositionType::Relative;
    // How far its edges are from those of the container; auto — not said.
    Length left, top, right, bottom;
    EdgeInsets margin;
    Align alignSelf = Align::Auto;
    float flexGrow = 0.f;
    float flexShrink = 0.f;
    Length flexBasis;
    // Auto — not set: as large as the layout makes it, with no least and no most.
    Length width, height;
    Length minWidth, minHeight;
    Length maxWidth, maxHeight;
};

// How its subviews are placed.
struct LayoutContainerProperties {
    FlexDirection flexDirection = FlexDirection::Column;
    Wrap flexWrap = Wrap::NoWrap;
    Justify justifyContent = Justify::Start;
    Align alignItems = Align::Stretch;
    Align alignContent = Align::Start;
    EdgeInsets padding;
    float gap = 0.f;    // between the subviews along the row
    float rowGap = 0.f; // between the lines of a wrapping row, and between the subviews of a column
};

struct LayoutProperties {
    LayoutItemProperties item;
    LayoutContainerProperties container;
};

} // namespace PandaUI
