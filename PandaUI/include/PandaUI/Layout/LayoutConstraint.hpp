#pragma once

#include "PandaUI/Core/Base.hpp"
#include "PandaUI/Layout/LayoutDiagnostic.hpp"

#include <cstddef>
#include <vector>

// Rectangles placed by conditions between their sides, middles and sizes (the Auto Layout of
// UIKit), and the solver that finds them. It stands on nothing but the rectangles: no view, no
// window, no renderer. ChildLayout::constraints places the subviews of a view by it
// (Layout/LayoutStrategy.hpp); solveConstraints is the direct call.
//
//     const LayoutItem area(1), badge(2);
//     const LayoutSolution solution = solveConstraints(
//         {{area.id, Rect(0, 0, 320, 80)}}, {badge.id},
//         {badge.right() == area.right() - 12, badge.centerY() == area.centerY(),
//          badge.width() == 2 * badge.height(), badge.height() == 24}
//     );                                            // solution.rects[0] is (260, 28, 48, 24)

namespace PandaUI {

// A side, the middle or a size of a rectangle (the NSLayoutConstraint.Attribute of UIKit). The
// y axis points down: Top is the smaller y.
enum class LayoutAttribute : uint8_t {
    Left,
    Right,
    Top,
    Bottom,
    CenterX,
    CenterY,
    Width,
    Height,
};

enum class LayoutRelation : uint8_t {
    LessThanOrEqual,
    Equal,
    GreaterThanOrEqual,
};

// How much a condition matters, from above 0 to 1000 (the UILayoutPriority of UIKit). REQUIRED
// has to hold. Anything less is a preference: it is kept as nearly as the required ones allow,
// a higher priority before a lower one — however many lower ones pull the other way.
struct LayoutPriority {
    static constexpr float REQUIRED = 1000.f;
    static constexpr float DEFAULT_HIGH = 750.f;
    static constexpr float DEFAULT_LOW = 250.f;
    // The lowest there is: a container that is asked how little room it needs is as small as
    // every other condition lets it be.
    static constexpr float FITTING_SIZE_LEVEL = 50.f;
};

// An attribute of an item.
struct LayoutAnchor {
    LayoutID item = 0;
    LayoutAttribute attribute = LayoutAttribute::Left;
};

// first (relation) multiplier × second + constant. A second anchor of no item (0) leaves a
// comparison with the constant: `width >= 80`.
struct LayoutConstraint {
    LayoutAnchor first;
    LayoutRelation relation = LayoutRelation::Equal;
    LayoutAnchor second;
    float multiplier = 1.f;
    float constant = 0.f;
    float priority = LayoutPriority::REQUIRED;

    // The same condition as a preference: `(poster.width() == 120).withPriority(500)`.
    LayoutConstraint withPriority(float priority) const {
        LayoutConstraint constraint = *this;
        constraint.priority = priority;
        return constraint;
    }
    // Whether the two say the same.
    bool isEqual(const LayoutConstraint &other) const {
        return first.item == other.first.item && first.attribute == other.first.attribute &&
               relation == other.relation && second.item == other.second.item &&
               second.attribute == other.second.attribute && multiplier == other.multiplier &&
               constant == other.constant && priority == other.priority;
    }
};

// An item as the conditions name it: `LayoutItem card(view->layoutID())`, then `card.left()`.
struct LayoutItem {
    LayoutID id = 0;

    LayoutItem() = default;
    LayoutItem(LayoutID id)
        : id(id) {}

    LayoutAnchor left() const {
        return {id, LayoutAttribute::Left};
    }
    LayoutAnchor right() const {
        return {id, LayoutAttribute::Right};
    }
    LayoutAnchor top() const {
        return {id, LayoutAttribute::Top};
    }
    LayoutAnchor bottom() const {
        return {id, LayoutAttribute::Bottom};
    }
    LayoutAnchor centerX() const {
        return {id, LayoutAttribute::CenterX};
    }
    LayoutAnchor centerY() const {
        return {id, LayoutAttribute::CenterY};
    }
    LayoutAnchor width() const {
        return {id, LayoutAttribute::Width};
    }
    LayoutAnchor height() const {
        return {id, LayoutAttribute::Height};
    }
};

/* ------------------------------ A condition as it is written ------------------------------ */

// The right side of a condition: multiplier × anchor + constant, or a number alone.
struct LayoutExpression {
    LayoutAnchor anchor;
    float multiplier = 1.f;
    float constant = 0.f;

    LayoutExpression(LayoutAnchor anchor)
        : anchor(anchor) {}
    LayoutExpression(float constant)
        : constant(constant) {}
    LayoutExpression(LayoutAnchor anchor, float multiplier, float constant)
        : anchor(anchor)
        , multiplier(multiplier)
        , constant(constant) {}

    // The condition with this on its right side.
    LayoutConstraint after(LayoutAnchor first, LayoutRelation relation) const {
        return {first, relation, anchor, multiplier, constant, LayoutPriority::REQUIRED};
    }
};

inline LayoutExpression operator*(float multiplier, LayoutAnchor anchor) {
    return LayoutExpression(anchor, multiplier, 0.f);
}
inline LayoutExpression operator*(LayoutAnchor anchor, float multiplier) {
    return LayoutExpression(anchor, multiplier, 0.f);
}
inline LayoutExpression operator+(LayoutExpression expression, float constant) {
    expression.constant += constant;
    return expression;
}
inline LayoutExpression operator-(LayoutExpression expression, float constant) {
    expression.constant -= constant;
    return expression;
}
// Each kind of right side has its own: with one for all of them a compiler of C++20, which also
// tries an equality the other way round, would find `a == b` of two anchors to have two meanings.
inline LayoutConstraint operator==(LayoutAnchor first, const LayoutExpression &second) {
    return second.after(first, LayoutRelation::Equal);
}
inline LayoutConstraint operator==(LayoutAnchor first, LayoutAnchor second) {
    return LayoutExpression(second).after(first, LayoutRelation::Equal);
}
inline LayoutConstraint operator==(LayoutAnchor first, float second) {
    return LayoutExpression(second).after(first, LayoutRelation::Equal);
}
inline LayoutConstraint operator<=(LayoutAnchor first, const LayoutExpression &second) {
    return second.after(first, LayoutRelation::LessThanOrEqual);
}
inline LayoutConstraint operator>=(LayoutAnchor first, const LayoutExpression &second) {
    return second.after(first, LayoutRelation::GreaterThanOrEqual);
}

/* ------------------------------ The solver ------------------------------ */

// A rectangle the conditions may name and the solver does not look for: the area the others
// are placed in.
struct LayoutKnownRect {
    LayoutID item = 0;
    Rect rect;
};

// How much one call may take. More, and it stops with LimitExceeded.
struct LayoutSolverLimits {
    size_t work = 20'000'000;         // numbers written while solving
    size_t memory = 16 * 1024 * 1024; // bytes of its tables
};

struct LayoutSolution {
    LayoutDiagnostic diagnostic;
    // A rectangle per item, in the order the items were given; none unless the diagnostic is Ok.
    // In the coordinates of the known rectangles, in points, not brought to whole ones.
    std::vector<Rect> rects;
};

// Finds the rectangles of `items` from the conditions. Every rectangle is in one system of
// coordinates, and no size is less than zero.
//
// Every required condition holds. Of the preferences the sum of what those of the highest
// priority miss by is made the least there can be, then the same of the next priority among
// what is left, and so on down: no number of weaker ones outweighs a stronger one. The result
// is the only one there is — it depends on nothing but the conditions, not on their order. Where
// they leave a choice, of a rectangle no condition pins or between two preferences of one
// priority that pull apart, the solver chooses nothing and says Ambiguous.
//
// Nothing is kept between two calls: to find the rectangles anew, give the conditions again.
LayoutSolution solveConstraints(
    const std::vector<LayoutKnownRect> &known,
    const std::vector<LayoutID> &items,
    const std::vector<LayoutConstraint> &constraints,
    const LayoutSolverLimits &limits = LayoutSolverLimits()
);

} // namespace PandaUI
