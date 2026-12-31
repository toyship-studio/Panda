#include "PandaUI/Layout/Layout.hpp"

#include "PandaUI/Core/View.hpp"
#include "PandaUI/Core/ViewInternal.hpp"

#include <cassert>

namespace PandaUI {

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

// The properties are kept with the view as they were set (LayoutProperties): a layout reads them
// from there.
struct Layout::Style {
    static LayoutItemProperties &item(const Layout &layout) {
        return layout.m_view->m_internal->properties.item;
    }

    static LayoutContainerProperties &container(const Layout &layout) {
        return layout.m_view->m_internal->properties.container;
    }

    // What is set again asks for no pass.
    template<typename Value>
    static void set(Layout &layout, Value &kept, const Value &value) {
        if (kept == value) { return; }
        kept = value;
        ViewInternal::invalidate(*layout.m_view);
    }

    // An edge that names several is each of them: a value is kept for the four edges alone, and
    // the one set last is the one in force.
    template<typename Value>
    static void setEdges(Layout &layout, Edge edge, Value &left, Value &top, Value &right, Value &bottom, Value value) {
        const bool all = edge == Edge::All;
        const bool horizontal = all || edge == Edge::Horizontal;
        const bool vertical = all || edge == Edge::Vertical;
        if (horizontal || edge == Edge::Left) { set(layout, left, value); }
        if (vertical || edge == Edge::Top) { set(layout, top, value); }
        if (horizontal || edge == Edge::Right) { set(layout, right, value); }
        if (vertical || edge == Edge::Bottom) { set(layout, bottom, value); }
    }

    static void setEdges(Layout &layout, Edge edge, EdgeInsets &insets, float value) {
        setEdges(layout, edge, insets.left, insets.top, insets.right, insets.bottom, value);
    }
};

const LayoutProperties &Layout::getProperties() const {
    return m_view->m_internal->properties;
}

/* ------------------------------ The view in its container ------------------------------ */

void Layout::setDisplay(Display display) {
    Style::set(*this, Style::item(*this).display, display);
}

Display Layout::getDisplay() const {
    return Style::item(*this).display;
}

void Layout::setPositionType(PositionType positionType) {
    Style::set(*this, Style::item(*this).positionType, positionType);
}

PositionType Layout::getPositionType() const {
    return Style::item(*this).positionType;
}

void Layout::setPosition(Edge edge, Length position) {
    LayoutItemProperties &item = Style::item(*this);
    Style::setEdges(*this, edge, item.left, item.top, item.right, item.bottom, position);
}

Length Layout::getPosition(Edge edge) const {
    const LayoutItemProperties &item = Style::item(*this);
    switch (edge) {
        case Edge::Left: return item.left;
        case Edge::Top: return item.top;
        case Edge::Right: return item.right;
        case Edge::Bottom: return item.bottom;
        // Of the edges of a composite one there is no single value.
        case Edge::Horizontal:
        case Edge::Vertical:
        case Edge::All: break;
    }
    return Length::autoValue();
}

void Layout::setInsets(EdgeInsets insets) {
    LayoutItemProperties &item = Style::item(*this);
    Style::set(*this, item.top, Length::points(insets.top));
    Style::set(*this, item.left, Length::points(insets.left));
    Style::set(*this, item.bottom, Length::points(insets.bottom));
    Style::set(*this, item.right, Length::points(insets.right));
}

void Layout::setMargin(float margin) {
    setMargin(Edge::All, margin);
}

void Layout::setMargin(Edge edge, float margin) {
    Style::setEdges(*this, edge, Style::item(*this).margin, margin);
}

void Layout::setMargin(EdgeInsets insets) {
    Style::set(*this, Style::item(*this).margin, insets);
}

EdgeInsets Layout::getMargin() const {
    return Style::item(*this).margin;
}

void Layout::setAlignSelf(Align align) {
    Style::set(*this, Style::item(*this).alignSelf, align);
}

Align Layout::getAlignSelf() const {
    return Style::item(*this).alignSelf;
}

void Layout::setFlexGrow(float flexGrow) {
    Style::set(*this, Style::item(*this).flexGrow, flexGrow);
}

float Layout::getFlexGrow() const {
    return Style::item(*this).flexGrow;
}

void Layout::setFlexShrink(float flexShrink) {
    Style::set(*this, Style::item(*this).flexShrink, flexShrink);
}

float Layout::getFlexShrink() const {
    return Style::item(*this).flexShrink;
}

void Layout::setFlexBasis(Length basis) {
    Style::set(*this, Style::item(*this).flexBasis, basis);
}

Length Layout::getFlexBasis() const {
    return Style::item(*this).flexBasis;
}

/* ------------------------------ Its size ------------------------------ */

void Layout::setWidth(Length width) {
    Style::set(*this, Style::item(*this).width, width);
}

Length Layout::getWidth() const {
    return Style::item(*this).width;
}

void Layout::setHeight(Length height) {
    Style::set(*this, Style::item(*this).height, height);
}

Length Layout::getHeight() const {
    return Style::item(*this).height;
}

void Layout::setSize(Size size) {
    setWidth(Length::points(size.width));
    setHeight(Length::points(size.height));
}

void Layout::setMinWidth(Length width) {
    Style::set(*this, Style::item(*this).minWidth, width);
}

Length Layout::getMinWidth() const {
    return Style::item(*this).minWidth;
}

void Layout::setMinHeight(Length height) {
    Style::set(*this, Style::item(*this).minHeight, height);
}

Length Layout::getMinHeight() const {
    return Style::item(*this).minHeight;
}

void Layout::setMaxWidth(Length width) {
    Style::set(*this, Style::item(*this).maxWidth, width);
}

Length Layout::getMaxWidth() const {
    return Style::item(*this).maxWidth;
}

void Layout::setMaxHeight(Length height) {
    Style::set(*this, Style::item(*this).maxHeight, height);
}

Length Layout::getMaxHeight() const {
    return Style::item(*this).maxHeight;
}

/* ------------------------------ Its subviews ------------------------------ */

void Layout::setFlexDirection(FlexDirection direction) {
    Style::set(*this, Style::container(*this).flexDirection, direction);
}

FlexDirection Layout::getFlexDirection() const {
    return Style::container(*this).flexDirection;
}

void Layout::setFlexWrap(Wrap wrap) {
    Style::set(*this, Style::container(*this).flexWrap, wrap);
}

Wrap Layout::getFlexWrap() const {
    return Style::container(*this).flexWrap;
}

void Layout::setJustifyContent(Justify justify) {
    Style::set(*this, Style::container(*this).justifyContent, justify);
}

Justify Layout::getJustifyContent() const {
    return Style::container(*this).justifyContent;
}

void Layout::setAlignItems(Align align) {
    Style::set(*this, Style::container(*this).alignItems, align);
}

Align Layout::getAlignItems() const {
    return Style::container(*this).alignItems;
}

void Layout::setAlignContent(Align align) {
    Style::set(*this, Style::container(*this).alignContent, align);
}

Align Layout::getAlignContent() const {
    return Style::container(*this).alignContent;
}

void Layout::setPadding(float padding) {
    setPadding(Edge::All, padding);
}

void Layout::setPadding(Edge edge, float padding) {
    Style::setEdges(*this, edge, Style::container(*this).padding, padding);
}

void Layout::setPadding(EdgeInsets insets) {
    Style::set(*this, Style::container(*this).padding, insets);
}

EdgeInsets Layout::getPadding() const {
    return Style::container(*this).padding;
}

void Layout::setGap(float gap) {
    Style::set(*this, Style::container(*this).gap, gap);
    Style::set(*this, Style::container(*this).rowGap, gap);
}

float Layout::getGap() const {
    return Style::container(*this).gap;
}

void Layout::setRowGap(float gap) {
    Style::set(*this, Style::container(*this).rowGap, gap);
}

float Layout::getRowGap() const {
    return Style::container(*this).rowGap;
}

} // namespace PandaUI
