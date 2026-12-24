#pragma once

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace PandaUI {

struct Size {
    float width, height;

    Size()
        : width(0)
        , height(0) {}

    Size(float width, float height)
        : width(width)
        , height(height) {}

    inline static Size zero() {
        return Size();
    }

    inline bool isZero() const {
        return width == 0 && height == 0;
    }
};

struct Point {
    float x, y;

    Point()
        : x(0)
        , y(0) {}

    Point(glm::vec2 p)
        : x(p.x)
        , y(p.y) {}

    Point(float x, float y)
        : x(x)
        , y(y) {}

    inline static Point zero() {
        return Point();
    }

    inline bool isZero() const {
        return x == 0 && y == 0;
    }
};

struct EdgeInsets;

struct Rect {
    Point origin;
    Size size;

    Rect()
        : origin()
        , size() {}

    Rect(Point origin, Size size)
        : origin(origin)
        , size(size) {}

    Rect(float x, float y, float width, float height)
        : origin(x, y)
        , size(width, height) {}

    Rect(int x, int y, int width, int height)
        : origin(x, y)
        , size(width, height) {}

    inline static Rect zero() {
        return Rect();
    }

    inline bool isZero() const {
        return origin.isZero() && size.isZero();
    }
    // Nothing lies in it: it has no width or no height.
    inline bool isEmpty() const {
        return size.width <= 0.f || size.height <= 0.f;
    }

    // The edges and the middle (the minX … maxY of a CGRect), the width and the height.
    inline float minX() const {
        return origin.x;
    }
    inline float midX() const {
        return origin.x + size.width * 0.5f;
    }
    inline float maxX() const {
        return origin.x + size.width;
    }
    inline float minY() const {
        return origin.y;
    }
    inline float midY() const {
        return origin.y + size.height * 0.5f;
    }
    inline float maxY() const {
        return origin.y + size.height;
    }
    inline float width() const {
        return size.width;
    }
    inline float height() const {
        return size.height;
    }

    // The point lies inside: the left and top edges included, the right and bottom ones not.
    inline bool contains(Point point) const {
        return point.x >= origin.x && point.y >= origin.y && point.x < origin.x + size.width &&
               point.y < origin.y + size.height;
    }
    // The two have a part in common; rectangles that only touch do not.
    inline bool intersects(Rect other) const {
        return !isEmpty() && !other.isEmpty() && other.minX() < maxX() && minX() < other.maxX() &&
               other.minY() < maxY() && minY() < other.maxY();
    }
    // The part the two have in common; a zero rectangle when they have none.
    inline Rect intersection(Rect other) const {
        if (!intersects(other)) { return Rect(); }
        const float left = std::max(minX(), other.minX());
        const float top = std::max(minY(), other.minY());
        return Rect(left, top, std::min(maxX(), other.maxX()) - left, std::min(maxY(), other.maxY()) - top);
    }
    // The smallest rectangle around the two (the union of two CGRects); an empty one adds nothing.
    inline Rect united(Rect other) const {
        if (isEmpty()) { return other; }
        if (other.isEmpty()) { return *this; }
        const float left = std::min(minX(), other.minX());
        const float top = std::min(minY(), other.minY());
        return Rect(left, top, std::max(maxX(), other.maxX()) - left, std::max(maxY(), other.maxY()) - top);
    }
    // Smaller by dx on the left and on the right and by dy at the top and at the bottom — larger
    // by negative ones; never less than nothing.
    inline Rect insetBy(float dx, float dy) const {
        return Rect(
            origin.x + dx, origin.y + dy, std::max(0.f, size.width - 2.f * dx), std::max(0.f, size.height - 2.f * dy)
        );
    }
    inline Rect offsetBy(float dx, float dy) const {
        return Rect(origin.x + dx, origin.y + dy, size.width, size.height);
    }
    // Smaller by the insets, each edge by its own.
    inline Rect inset(const EdgeInsets &insets) const;
};

struct Color {
    float r, g, b, a;

    constexpr Color()
        : r(1)
        , g(0)
        , b(0)
        , a(1) {}

    Color(glm::vec4 c)
        : r(c.x)
        , g(c.y)
        , b(c.z)
        , a(c.w) {}

    constexpr Color(float r, float g, float b, float a = 1.f)
        : r(r)
        , g(g)
        , b(b)
        , a(a) {}

    constexpr Color(uint32_t rgba)
        : r(static_cast<uint8_t>(rgba >> 24) / 255.f)
        , g(static_cast<uint8_t>(rgba >> 16) / 255.f)
        , b(static_cast<uint8_t>(rgba >> 8) / 255.f)
        , a(static_cast<uint8_t>(rgba >> 0) / 255.f) {}

    operator glm::vec4() const {
        return {r, g, b, a};
    }

    constexpr bool operator==(const Color &other) const {
        return r == other.r && g == other.g && b == other.b && a == other.a;
    }
    constexpr bool operator!=(const Color &other) const {
        return !(*this == other);
    }

    // The same color with another alpha (the withAlphaComponent of a UIColor).
    constexpr Color withAlpha(float alpha) const {
        return Color(r, g, b, alpha);
    }

    // The colors that have a name everywhere (those of UIColor).
    static constexpr Color clear() {
        return Color(0.f, 0.f, 0.f, 0.f);
    }
    static constexpr Color black() {
        return Color(0.f, 0.f, 0.f, 1.f);
    }
    static constexpr Color darkGray() {
        return Color(1.f / 3.f, 1.f / 3.f, 1.f / 3.f, 1.f);
    }
    static constexpr Color gray() {
        return Color(0.5f, 0.5f, 0.5f, 1.f);
    }
    static constexpr Color lightGray() {
        return Color(2.f / 3.f, 2.f / 3.f, 2.f / 3.f, 1.f);
    }
    static constexpr Color white() {
        return Color(1.f, 1.f, 1.f, 1.f);
    }
    static constexpr Color red() {
        return Color(1.f, 0.f, 0.f, 1.f);
    }
    static constexpr Color green() {
        return Color(0.f, 1.f, 0.f, 1.f);
    }
    static constexpr Color blue() {
        return Color(0.f, 0.f, 1.f, 1.f);
    }
    static constexpr Color cyan() {
        return Color(0.f, 1.f, 1.f, 1.f);
    }
    static constexpr Color yellow() {
        return Color(1.f, 1.f, 0.f, 1.f);
    }
    static constexpr Color magenta() {
        return Color(1.f, 0.f, 1.f, 1.f);
    }
    static constexpr Color orange() {
        return Color(1.f, 0.5f, 0.f, 1.f);
    }
    static constexpr Color purple() {
        return Color(0.5f, 0.f, 0.5f, 1.f);
    }
    static constexpr Color brown() {
        return Color(0.6f, 0.4f, 0.2f, 1.f);
    }
};

// The distances from the four edges of a rectangle, in the order of a UIEdgeInsets.
struct EdgeInsets {
    float top, left, bottom, right;

    EdgeInsets(float top, float left, float bottom, float right)
        : top(top)
        , left(left)
        , bottom(bottom)
        , right(right) {}

    EdgeInsets()
        : top(0.f)
        , left(0.f)
        , bottom(0.f)
        , right(0.f) {}

    inline static EdgeInsets zero() {
        return EdgeInsets();
    }

    bool operator==(const EdgeInsets &other) const {
        return top == other.top && left == other.left && right == other.right && bottom == other.bottom;
    }

    bool operator!=(const EdgeInsets &other) const {
        return !(*this == other);
    }
};

inline Rect Rect::inset(const EdgeInsets &insets) const {
    return Rect(
        origin.x + insets.left,
        origin.y + insets.top,
        std::max(0.f, size.width - insets.left - insets.right),
        std::max(0.f, size.height - insets.top - insets.bottom)
    );
}

// The radius of each corner, clockwise from the top left. A uniform value is the common case; a
// tab (round on top, flat below) or a bar segment (round on one side) differ per corner.
struct CornerRadii {
    float topLeft = 0.f, topRight = 0.f, bottomRight = 0.f, bottomLeft = 0.f;

    constexpr CornerRadii() = default;
    constexpr CornerRadii(float radius)
        : topLeft(radius)
        , topRight(radius)
        , bottomRight(radius)
        , bottomLeft(radius) {}
    constexpr CornerRadii(float topLeft, float topRight, float bottomRight, float bottomLeft)
        : topLeft(topLeft)
        , topRight(topRight)
        , bottomRight(bottomRight)
        , bottomLeft(bottomLeft) {}

    static constexpr CornerRadii top(float radius) {
        return CornerRadii(radius, radius, 0.f, 0.f);
    }
    static constexpr CornerRadii bottom(float radius) {
        return CornerRadii(0.f, 0.f, radius, radius);
    }
    static constexpr CornerRadii left(float radius) {
        return CornerRadii(radius, 0.f, 0.f, radius);
    }
    static constexpr CornerRadii right(float radius) {
        return CornerRadii(0.f, radius, radius, 0.f);
    }

    constexpr bool isUniform() const {
        return topLeft == topRight && topRight == bottomRight && bottomRight == bottomLeft;
    }
    constexpr bool isZero() const {
        return topLeft <= 0.f && topRight <= 0.f && bottomRight <= 0.f && bottomLeft <= 0.f;
    }
    constexpr float max() const {
        float result = topLeft;
        if (topRight > result) { result = topRight; }
        if (bottomRight > result) { result = bottomRight; }
        if (bottomLeft > result) { result = bottomLeft; }
        return result;
    }
    constexpr bool operator==(const CornerRadii &other) const {
        return topLeft == other.topLeft && topRight == other.topRight && bottomRight == other.bottomRight &&
               bottomLeft == other.bottomLeft;
    }
    constexpr bool operator!=(const CornerRadii &other) const {
        return !(*this == other);
    }
};

// A transform of the plane that keeps lines straight and parallel (the CGAffineTransform of
// Core Graphics): the point (x, y) goes to (a·x + c·y + tx, b·x + d·y + ty). What a view drawn
// scaled or turned is drawn by (View::setScale, View::setRotation), and what a view that draws
// by itself gives the renderer for a part of its picture (UIRenderer::pushTransform).
struct AffineTransform {
    float a = 1.f, b = 0.f, c = 0.f, d = 1.f, tx = 0.f, ty = 0.f;

    // The transform that changes nothing.
    static AffineTransform identity() {
        return AffineTransform();
    }
    static AffineTransform translation(Point by) {
        AffineTransform transform;
        transform.tx = by.x;
        transform.ty = by.y;
        return transform;
    }
    // Scaled by `scale`, then turned `degrees` clockwise, the point `about` staying in its place.
    static AffineTransform make(Size scale, float degrees, Point about) {
        const float radians = degrees * 0.01745329251994329577f;
        float cosine = std::cos(radians);
        float sine = std::sin(radians);
        // A whole number of quarter turns is exact: what is turned all the way round is not
        // turned, and what is turned upside down still lies along the axes.
        if (std::abs(sine) < 1.e-6f) {
            sine = 0.f;
            cosine = cosine < 0.f ? -1.f : 1.f;
        } else if (std::abs(cosine) < 1.e-6f) {
            cosine = 0.f;
            sine = sine < 0.f ? -1.f : 1.f;
        }
        AffineTransform transform;
        transform.a = cosine * scale.width;
        transform.b = sine * scale.width;
        transform.c = -sine * scale.height;
        transform.d = cosine * scale.height;
        transform.tx = about.x - (transform.a * about.x + transform.c * about.y);
        transform.ty = about.y - (transform.b * about.x + transform.d * about.y);
        return transform;
    }
    static AffineTransform scale(Size scale, Point about = {}) {
        return make(scale, 0.f, about);
    }
    static AffineTransform rotation(float degrees, Point about = {}) {
        return make(Size(1.f, 1.f), degrees, about);
    }
    // As Core Graphics makes them: moved by (x, y); scaled along the axes about the origin; turned
    // about the origin by an angle in RADIANS, clockwise on a screen (y goes down) —
    // CGAffineTransform(translationX:y:), (scaleX:y:) and (rotationAngle:).
    static AffineTransform translation(float x, float y) {
        return translation(Point(x, y));
    }
    static AffineTransform scale(float x, float y) {
        return make(Size(x, y), 0.f, Point());
    }
    static AffineTransform rotationAngle(float radians) {
        return make(Size(1.f, 1.f), radians * 57.29577951308232f, Point());
    }

    bool isIdentity() const {
        return a == 1.f && b == 0.f && c == 0.f && d == 1.f && tx == 0.f && ty == 0.f;
    }
    // Neither turned nor skewed: a rectangle along the axes stays one.
    bool keepsAxes() const {
        return b == 0.f && c == 0.f;
    }
    // Something of the plane is left of it: a scale of zero flattens it into a line or a point.
    bool isInvertible() const {
        const float determinant = a * d - b * c;
        return determinant > 1.e-12f || determinant < -1.e-12f;
    }
    // The smaller of the two scales along the axes of what is transformed.
    float minScale() const {
        return std::min(std::sqrt(a * a + b * b), std::sqrt(c * c + d * d));
    }

    Point apply(Point point) const {
        return Point(a * point.x + c * point.y + tx, b * point.x + d * point.y + ty);
    }
    // A direction or a distance: scaled and turned, not moved.
    Point applyToVector(Point vector) const {
        return Point(a * vector.x + c * vector.y, b * vector.x + d * vector.y);
    }
    // The rectangle along the axes around what the rectangle becomes.
    Rect boundsOf(Rect rect) const {
        // Only moved, it is the same rectangle: of the same size to the last digit.
        if (a == 1.f && b == 0.f && c == 0.f && d == 1.f) { return rect.offsetBy(tx, ty); }
        const Point corners[4] = {
            apply(rect.origin),
            apply(Point(rect.origin.x + rect.size.width, rect.origin.y)),
            apply(Point(rect.origin.x + rect.size.width, rect.origin.y + rect.size.height)),
            apply(Point(rect.origin.x, rect.origin.y + rect.size.height)),
        };
        float left = corners[0].x, right = corners[0].x, top = corners[0].y, bottom = corners[0].y;
        for (const Point &corner : corners) {
            left = std::min(left, corner.x);
            right = std::max(right, corner.x);
            top = std::min(top, corner.y);
            bottom = std::max(bottom, corner.y);
        }
        return Rect(left, top, right - left, bottom - top);
    }
    // The transform that takes every point back; of one that is not invertible — itself.
    AffineTransform inverted() const {
        if (!isInvertible()) { return *this; }
        const float determinant = a * d - b * c;
        AffineTransform inverse;
        inverse.a = d / determinant;
        inverse.b = -b / determinant;
        inverse.c = -c / determinant;
        inverse.d = a / determinant;
        inverse.tx = -(inverse.a * tx + inverse.c * ty);
        inverse.ty = -(inverse.b * tx + inverse.d * ty);
        return inverse;
    }
    // This one after `first`: (outer * first).apply(p) is outer.apply(first.apply(p)).
    AffineTransform operator*(const AffineTransform &first) const {
        AffineTransform result;
        result.a = a * first.a + c * first.b;
        result.b = b * first.a + d * first.b;
        result.c = a * first.c + c * first.d;
        result.d = b * first.c + d * first.d;
        result.tx = a * first.tx + c * first.ty + tx;
        result.ty = b * first.tx + d * first.ty + ty;
        return result;
    }
    // This one, then `next` — in the order of Core Graphics (CGAffineTransform.concatenating):
    // a.concatenating(b).apply(p) is b.apply(a.apply(p)).
    AffineTransform concatenating(const AffineTransform &next) const {
        return next * *this;
    }
    // As Core Graphics changes one — what is named happens FIRST, this transform after it:
    // moved by (x, y), scaled, turned by an angle in radians (translatedBy(x:y:), scaledBy(x:y:),
    // rotated(by:)).
    AffineTransform translatedBy(float x, float y) const {
        return *this * translation(x, y);
    }
    AffineTransform scaledBy(float x, float y) const {
        return *this * scale(x, y);
    }
    AffineTransform rotatedBy(float radians) const {
        return *this * rotationAngle(radians);
    }
    bool operator==(const AffineTransform &other) const {
        return a == other.a && b == other.b && c == other.c && d == other.d && tx == other.tx && ty == other.ty;
    }
    bool operator!=(const AffineTransform &other) const {
        return !(*this == other);
    }
};

} // namespace PandaUI
