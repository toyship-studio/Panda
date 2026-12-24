#include "PandaUI/Elements/ScrollView.hpp"

#include "PandaUI/Core/Profile.hpp"
#include "PandaUI/Core/ViewInternal.hpp"

#include <yoga/Yoga.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace PandaUI {

namespace {

    constexpr float OVERSCROLL_LIMIT = 24.f;          // Visual soft limit for rubber-band stretch in points.
    constexpr float OVERSCROLL_RESISTANCE = 14.f;     // Higher values make overscroll harder to pull further.
    constexpr float OVERSCROLL_INPUT_VELOCITY = 60.f; // Converts overscroll input delta into spring velocity.
    constexpr double DRAG_VELOCITY_TIME = 0.1; // Seconds before the release whose way makes the speed of a throw.
    constexpr float SCROLL_DECELERATION = 2.f; // Exponential slowdown of what a drag threw, that of a UIScrollView.
    constexpr float SCROLL_STOP_VELOCITY = 2.5f;      // Velocity threshold where inertial scrolling snaps to stop.
    constexpr float CATCH_VELOCITY = 60.f;            // Faster (a point a frame) a finger coming down stops it and presses nothing.
    constexpr float BOUNCE_STIFFNESS = 180.f;         // Spring strength pulling overscroll back to zero.
    constexpr float BOUNCE_DAMPING = 24.f;            // Spring damping; higher values reduce oscillation.
    constexpr float BOUNCE_SNAP_DISTANCE = 0.25f;     // Distance threshold where bounce snaps exactly to zero.
    constexpr float BOUNCE_SNAP_VELOCITY = 2.f;       // Velocity threshold where bounce snaps exactly to zero.

    float overscrollResistance(float overscroll) {
        const float normalized = std::abs(overscroll) / OVERSCROLL_LIMIT;
        return 1.f / (1.f + normalized * OVERSCROLL_RESISTANCE);
    }

    float applyOverscrollResistance(float delta, float overscroll) {
        return delta * overscrollResistance(overscroll);
    }

} // namespace

ScrollView::ScrollView()
    : m_contentSize()
    , m_contentOffset()
    , m_scrollVelocity()
    , m_overscrollOffset()
    , m_overscrollVelocity()
    , m_dragPointerId(0)
    , m_scrollDirection(ScrollDirection::Vertical)
    , m_scrollEnabled(true)
    , m_bounces(true)
    , m_automaticallyAdjustsContentSize(true)
    , m_isDragging(false)
    , m_isScrollGestureActive(false)
    , m_ignoreMomentumUntilNextGesture(false) {
    setBackgroundColor(Color(0x00000000));
    setClipsToBounds(true);

    // The box of the content, which begins where the view does.
    m_internal->content = YGNodeNew();
    updateMeasure();
    YGNodeStyleSetPosition(m_internal->content, YGEdgeLeft, 0.f);
    YGNodeStyleSetPosition(m_internal->content, YGEdgeTop, 0.f);
    YGNodeInsertChild(m_internal->ref, m_internal->content, 0);
    updateContentLayout();
}

void ScrollView::setContentSize(Size size) {
    const bool sizeChanged = m_contentSize.width != size.width || m_contentSize.height != size.height;
    m_automaticallyAdjustsContentSize = false;
    m_contentSize = size;
    updateContentLayout();
    if (!sizeChanged) {
        applyContentOffset();
        return;
    }
    m_contentOffset = clampedContentOffset(m_contentOffset);
    if (!m_bounces) {
        m_scrollVelocity = Point();
        m_overscrollOffset = Point();
        m_overscrollVelocity = Point();
    }
    applyContentOffset();
}

void ScrollView::setAutomaticallyAdjustsContentSize(bool automaticallyAdjustsContentSize) {
    if (m_automaticallyAdjustsContentSize == automaticallyAdjustsContentSize) { return; }
    m_automaticallyAdjustsContentSize = automaticallyAdjustsContentSize;
    updateContentLayout();
    if (!m_automaticallyAdjustsContentSize) {
        m_contentOffset = clampedContentOffset(m_contentOffset);
        applyContentOffset();
    }
}

void ScrollView::setContentOffset(Point offset) {
    const bool measured = m_contentSize.width > 0.f || m_contentSize.height > 0.f;
    m_hasPendingContentOffset = !measured;
    if (!measured) { m_pendingContentOffset = offset; }
    setContentOffsetInternal(offset);
}

void ScrollView::setContentOffset(Point offset, bool animated) {
    if (!animated) {
        setContentOffset(offset);
        return;
    }
    animate(Motion::standard, [this, offset] { setContentOffset(offset); });
}

bool ScrollView::scrollRectToVisible(Rect rect, bool animated) {
    if (!animated) { return scrollRectToVisible(rect); }
    bool scrolled = false;
    animate(Motion::standard, [this, rect, &scrolled] { scrolled = scrollRectToVisible(rect); });
    return scrolled;
}

bool ScrollView::scrollRectToVisible(Rect rect) {
    const Size size = getFrame().size;
    // How far along one axis the content has to move for [start, start + length) to fit [0, size).
    auto shift = [](float start, float length, float size) {
        if (start < 0.f || length > size) { return start; }
        if (start + length > size) { return start + length - size; }
        return 0.f;
    };
    Point offset = m_contentOffset;
    if (allowsHorizontalScroll()) { offset.x += shift(rect.minX() - offset.x, rect.width(), size.width); }
    if (allowsVerticalScroll()) { offset.y += shift(rect.minY() - offset.y, rect.height(), size.height); }
    offset = clampedContentOffset(offset);
    if (offset.x == m_contentOffset.x && offset.y == m_contentOffset.y) { return false; }
    setContentOffsetInternal(offset);
    setNeedsDisplay();
    return true;
}

void ScrollView::setOnScroll(ScrollCallback callback) {
    m_onScroll = std::move(callback);
}

void ScrollView::setScrollDirection(ScrollDirection direction) {
    if (m_scrollDirection == direction) { return; }
    m_scrollDirection = direction;
    updateContentLayout();
    setContentOffsetInternal(m_contentOffset);
}

void ScrollView::setSizesToContent(bool sizesToContent) {
    if (m_sizesToContent == sizesToContent) { return; }
    m_sizesToContent = sizesToContent;
    layout().setFlexShrink(sizesToContent ? 1.f : 0.f);
    updateContentLayout();
}

void ScrollView::setBounces(bool bounces) {
    m_bounces = bounces;
    if (!m_bounces) {
        m_overscrollOffset = Point();
        m_overscrollVelocity = Point();
        applyContentOffset();
    }
}

bool ScrollView::pointerDown(PointerEvent &event) {
    if (!m_scrollEnabled) { return false; }
    // A finger is the context's to decide (takesTouch): it may begin on a button of the content and
    // still scroll. The left button of a mouse drags the content at once.
    if (event.type != PointerType::Mouse || event.button != PointerButton::Left) { return false; }
    beginDrag(event);
    return true;
}

void ScrollView::beginDrag(const PointerEvent &event) {
    m_isDragging = true;
    m_isScrollGestureActive = false;
    m_ignoreMomentumUntilNextGesture = false;
    m_scrollVelocity = Point();
    m_overscrollVelocity = Point();
    m_dragPointerId = event.pointerId;
    m_dragPath.assign(1, {event.timestamp, event.position});
}

bool ScrollView::pointerMove(PointerEvent &event) {
    if (!m_scrollEnabled || !m_isDragging || event.pointerId != m_dragPointerId) { return false; }
    // The place of the pointer in the content is no measure of how far it went: the content goes
    // with it.
    const Point last = m_dragPath.back().position;
    const Point delta = distanceFromWindow(Point(event.position.x - last.x, event.position.y - last.y));
    std::erase_if(m_dragPath, [&](const DragPoint &point) {
        return event.timestamp - point.time > DRAG_VELOCITY_TIME;
    });
    m_dragPath.push_back({event.timestamp, event.position});
    scrollBy(Point(allowsHorizontalScroll() ? -delta.x : 0.f, allowsVerticalScroll() ? -delta.y : 0.f));
    return true;
}

bool ScrollView::pointerUp(PointerEvent &event) {
    if (!m_isDragging || event.pointerId != m_dragPointerId) { return false; }
    m_isDragging = false;
    // The content goes on with the speed of the drag; what is pulled past its end comes back from
    // the speed it was pulled with there.
    const Point velocity = dragVelocity(event.timestamp);
    const auto letGo = [](float speed, float overscroll, float &scrolls, float &springs) {
        if (overscroll == 0.f) {
            scrolls = speed;
        } else {
            springs = speed * overscrollResistance(overscroll);
        }
    };
    letGo(velocity.x, m_overscrollOffset.x, m_scrollVelocity.x, m_overscrollVelocity.x);
    letGo(velocity.y, m_overscrollOffset.y, m_scrollVelocity.y, m_overscrollVelocity.y);
    return true;
}

Point ScrollView::dragVelocity(double releaseTime) const {
    // By the moments of the events, not by their number: a screen that tells of a finger 120 times
    // a second throws the content as far as one that does 60 times. A pointer that stood still
    // before it was let go throws nothing.
    const auto first = std::find_if(m_dragPath.begin(), m_dragPath.end(), [&](const DragPoint &point) {
        return releaseTime - point.time <= DRAG_VELOCITY_TIME;
    });
    if (first == m_dragPath.end()) { return {}; }
    const DragPoint &last = m_dragPath.back();
    const auto seconds = static_cast<float>(last.time - first->time);
    if (seconds <= 0.f) { return {}; }
    const Point way =
        distanceFromWindow(Point(last.position.x - first->position.x, last.position.y - first->position.y));
    return Point(allowsHorizontalScroll() ? -way.x / seconds : 0.f, allowsVerticalScroll() ? -way.y / seconds : 0.f);
}

bool ScrollView::takesTouch(const PointerEvent &event, Point moved) {
    if (!m_scrollEnabled || m_isDragging) { return false; }
    if (moved.x == 0.f && moved.y == 0.f) {
        // At the down: only a scroll view still moving to the eye — the finger stops it. What is left
        // of a slow drag does not swallow the tap of a button.
        const float speed = std::sqrt(m_scrollVelocity.x * m_scrollVelocity.x + m_scrollVelocity.y * m_scrollVelocity.y);
        if (speed < CATCH_VELOCITY && !hasOverscroll()) { return false; }
    } else {
        // Past the slop: the way the finger went, if the content can go along it.
        const bool across = std::abs(moved.x) > std::abs(moved.y);
        const bool can = across ? allowsHorizontalScroll() && maxContentOffsetX() > 0.f
                                : allowsVerticalScroll() && maxContentOffsetY() > 0.f;
        if (!can) { return false; }
    }
    beginDrag(event); // the slop is not a jump: the content goes from here
    return true;
}

void ScrollView::interactionCancelled() {
    m_isDragging = false; // another took the finger, or the view left the tree
}

bool ScrollView::scroll(ScrollEvent &event) {
    if (!m_scrollEnabled) { return false; }
    if (event.magnification != 0.f) { return false; } // a pinch scrolls nothing
    const Point delta = scrollDelta(event);
    // At its end the view leaves a new turn of the wheel to a scroll view around it that can still
    // go that way: a list inside a page scrolls the page once it shows its last row. With nobody
    // around to take it the pull past the end is this view's own (the bounce).
    if (leavesToOuter(event, delta)) { return false; }
    if (event.isMomentum) {
        m_isScrollGestureActive = false;
    } else if (event.isTrackpad) {
        m_isScrollGestureActive = !event.isGestureEnded;
    } else {
        m_isScrollGestureActive = false;
    }

    if (!event.isMomentum) {
        m_scrollVelocity = Point();
        m_ignoreMomentumUntilNextGesture = false;
    }
    if (event.isMomentum && m_ignoreMomentumUntilNextGesture) { return true; }

    const ScrollResult result = scrollBy(delta);

    if (event.isMomentum && result.createdOverscroll) { m_ignoreMomentumUntilNextGesture = true; }

    return result.moved;
}

Point ScrollView::scrollDelta(const ScrollEvent &event) const {
    const float scrollScale = event.isTrackpad ? 48.f : 42.f;
    Point delta = distanceFromWindow(event.delta);
    // Horizontal-only scroll (tab bar): the vertical mouse wheel is mapped to the horizontal axis —
    // a mouse has no horizontal axis; a trackpad gesture (with a real X delta) is left untouched.
    if (allowsHorizontalScroll() && !allowsVerticalScroll() && delta.x == 0.f) { delta.x = delta.y; }
    return Point(
        allowsHorizontalScroll() ? -delta.x * scrollScale : 0.f, allowsVerticalScroll() ? -delta.y * scrollScale : 0.f
    );
}

bool ScrollView::canScrollBy(Point delta) {
    const auto goes = [](float offset, float by, float maxOffset) {
        return by != 0.f && std::clamp(offset + by, 0.f, maxOffset) != offset;
    };
    return goes(m_contentOffset.x, delta.x, maxContentOffsetX()) ||
           goes(m_contentOffset.y, delta.y, maxContentOffsetY());
}

bool ScrollView::leavesToOuter(const ScrollEvent &event, Point delta) {
    // A swipe that began here stays here to its end, and so does a view that is still pulled past
    // its end.
    if (event.isMomentum || (event.isTrackpad && m_isScrollGestureActive) || hasOverscroll()) { return false; }
    if (canScrollBy(delta)) { return false; }
    for (View *outer = getSuperview(); outer != nullptr; outer = outer->getSuperview()) {
        auto *scrollView = dynamic_cast<ScrollView *>(outer);
        if (scrollView != nullptr && scrollView->m_scrollEnabled &&
            scrollView->canScrollBy(scrollView->scrollDelta(event))) {
            return true;
        }
    }
    return false;
}

void ScrollView::update(double deltaTime) {
    PANDA_UI_PROFILE_SCOPE_N("PandaUI::ScrollView::update");
    if (m_isDragging) { return; }

    if (hasScrollVelocity()) {
        const float dt = static_cast<float>(deltaTime);
        scrollBy(Point(m_scrollVelocity.x * dt, m_scrollVelocity.y * dt));
        // Come to its end, the content gives the spring there the speed it came with — whatever
        // part of the frame was left past the end.
        const auto goOn = [&](float &velocity, float overscroll, float &springs) {
            if (overscroll == 0.f) {
                updateScrollVelocityAxis(velocity, deltaTime);
            } else {
                springs = velocity;
                velocity = 0.f;
            }
        };
        goOn(m_scrollVelocity.x, m_overscrollOffset.x, m_overscrollVelocity.x);
        goOn(m_scrollVelocity.y, m_overscrollOffset.y, m_overscrollVelocity.y);
    }

    if (m_isScrollGestureActive || !hasOverscroll()) { return; }

    updateOverscrollAxis(m_overscrollOffset.x, m_overscrollVelocity.x, deltaTime);
    updateOverscrollAxis(m_overscrollOffset.y, m_overscrollVelocity.y, deltaTime);
    applyContentOffset();
}

void ScrollView::layoutSubviews() {
    // Not laid out — the tab it is in is not the selected one, its panel is folded away: the view
    // has no size and neither has its content. Nothing is to be measured then, and the place it
    // was scrolled to stays its own: it is there again when the view is shown.
    if (getFrame().size.width <= 0.f && getFrame().size.height <= 0.f) { return; }
    syncAutomaticContentSize();
    if (m_hasPendingContentOffset &&
        (m_contentSize.width > 0.f || m_contentSize.height > 0.f)) {
        m_hasPendingContentOffset = false;
        m_contentOffset = m_pendingContentOffset;
    }
    // The viewport may have grown (window resize/fullscreen) with unchanged content — the offset
    // is re-clamped to the new maximum, otherwise the content stays shifted for no reason.
    const Point clamped = clampedContentOffset(m_contentOffset);
    if (clamped.x != m_contentOffset.x || clamped.y != m_contentOffset.y) { m_contentOffset = clamped; }
    applyContentOffset();
}

bool ScrollView::allowsHorizontalScroll() const {
    return m_scrollDirection == ScrollDirection::Horizontal || m_scrollDirection == ScrollDirection::Both;
}

bool ScrollView::allowsVerticalScroll() const {
    return m_scrollDirection == ScrollDirection::Vertical || m_scrollDirection == ScrollDirection::Both;
}

float ScrollView::maxContentOffsetX() {
    return std::max(0.f, m_contentSize.width - getFrame().size.width);
}

float ScrollView::maxContentOffsetY() {
    return std::max(0.f, m_contentSize.height - getFrame().size.height);
}

bool ScrollView::hasOverscroll() const {
    return m_overscrollOffset.x != 0.f || m_overscrollOffset.y != 0.f;
}

bool ScrollView::hasScrollVelocity() const {
    return m_scrollVelocity.x != 0.f || m_scrollVelocity.y != 0.f;
}

Point ScrollView::clampedContentOffset(Point offset) {
    return Point(
        allowsHorizontalScroll() ? std::clamp(offset.x, 0.f, maxContentOffsetX()) : 0.f,
        allowsVerticalScroll() ? std::clamp(offset.y, 0.f, maxContentOffsetY()) : 0.f
    );
}

ScrollView::ScrollResult ScrollView::applyScrollAxis(
    float &offset, float &overscroll, float &velocity, float delta, float maxOffset, bool isEnabled
) {
    const float previousOffset = offset;
    const float previousOverscroll = overscroll;

    if (!isEnabled) {
        offset = 0.f;
        overscroll = 0.f;
        velocity = 0.f;
        return {previousOffset != offset || previousOverscroll != overscroll, false};
    }

    if (delta == 0.f) { return {}; }

    if (!m_bounces) {
        const float nextOffset = std::clamp(offset + delta, 0.f, maxOffset);
        const bool moved = nextOffset != offset;
        offset = nextOffset;
        overscroll = 0.f;
        velocity = 0.f;
        return {moved, false};
    }

    if (overscroll != 0.f) {
        if (overscroll * delta > 0.f) {
            const float dampedDelta = applyOverscrollResistance(delta, overscroll);
            overscroll += dampedDelta;
            velocity = dampedDelta * OVERSCROLL_INPUT_VELOCITY;
            return {true, true};
        }

        const float nextOverscroll = overscroll + delta;
        if (overscroll * nextOverscroll > 0.f) {
            overscroll = nextOverscroll;
            velocity = delta * OVERSCROLL_INPUT_VELOCITY;
            return {true, false};
        }

        delta = nextOverscroll;
        overscroll = 0.f;
        velocity = 0.f;
    }

    const float requestedOffset = offset + delta;
    const float clampedOffset = std::clamp(requestedOffset, 0.f, maxOffset);
    const float overflow = requestedOffset - clampedOffset;
    offset = clampedOffset;

    if (overflow == 0.f) { return {previousOffset != offset || previousOverscroll != overscroll, false}; }

    const float dampedOverflow = applyOverscrollResistance(overflow, overscroll);
    overscroll += dampedOverflow;
    velocity = dampedOverflow * OVERSCROLL_INPUT_VELOCITY;
    return {true, true};
}

ScrollView::ScrollResult ScrollView::scrollBy(Point delta) {
    ScrollResult result;
    const ScrollResult horizontal = applyScrollAxis(
        m_contentOffset.x,
        m_overscrollOffset.x,
        m_overscrollVelocity.x,
        delta.x,
        maxContentOffsetX(),
        allowsHorizontalScroll()
    );
    const ScrollResult vertical = applyScrollAxis(
        m_contentOffset.y,
        m_overscrollOffset.y,
        m_overscrollVelocity.y,
        delta.y,
        maxContentOffsetY(),
        allowsVerticalScroll()
    );
    result.moved = horizontal.moved || vertical.moved;
    result.createdOverscroll = horizontal.createdOverscroll || vertical.createdOverscroll;
    if (result.moved) { applyContentOffset(); }
    return result;
}

void ScrollView::setContentOffsetInternal(Point offset) {
    m_contentOffset = clampedContentOffset(offset);
    m_scrollVelocity = Point();
    m_overscrollOffset = Point();
    m_overscrollVelocity = Point();
    applyContentOffset();
}

void ScrollView::updateScrollVelocityAxis(float &velocity, double deltaTime) {
    if (velocity == 0.f) { return; }

    velocity *= std::exp(-SCROLL_DECELERATION * static_cast<float>(deltaTime));
    if (std::abs(velocity) <= SCROLL_STOP_VELOCITY) { velocity = 0.f; }
}

void ScrollView::updateOverscrollAxis(float &overscroll, float &velocity, double deltaTime) {
    if (overscroll == 0.f && velocity == 0.f) { return; }

    const float dt = static_cast<float>(deltaTime);
    const float acceleration = -BOUNCE_STIFFNESS * overscroll - BOUNCE_DAMPING * velocity;
    velocity += acceleration * dt;
    overscroll += velocity * dt;

    if (std::abs(overscroll) <= BOUNCE_SNAP_DISTANCE && std::abs(velocity) <= BOUNCE_SNAP_VELOCITY) {
        overscroll = 0.f;
        velocity = 0.f;
    }
}

void ScrollView::updateContentLayout() {
    const YGNodeRef view = m_internal->ref;
    const YGNodeRef content = m_internal->content;
    const bool automatic = m_automaticallyAdjustsContentSize;
    const bool horizontal = allowsHorizontalScroll();
    const bool vertical = allowsVerticalScroll();
    // A view that sizes to its content keeps it in the flow, and is a scroll box to the layout
    // (overflow: scroll): the content is measured there at its whole length along the axis, and
    // the view takes that length as far as the room it is given allows. Otherwise the content lies
    // over the view and counts for nothing in its size.
    const bool inFlow = m_sizesToContent && automatic && horizontal != vertical;
    YGNodeStyleSetPositionType(content, inFlow ? YGPositionTypeRelative : YGPositionTypeAbsolute);
    YGNodeStyleSetOverflow(view, inFlow ? YGOverflowScroll : YGOverflowVisible);
    YGNodeStyleSetFlexDirection(view, inFlow && horizontal ? YGFlexDirectionRow : YGFlexDirectionColumn);
    setNeedsLayout();

    if (!automatic) {
        YGNodeStyleSetWidth(content, m_contentSize.width);
        YGNodeStyleSetHeight(content, m_contentSize.height);
        YGNodeStyleSetMinWidth(content, YGUndefined);
        YGNodeStyleSetMinHeight(content, YGUndefined);
        return;
    }
    // As long as the subviews need along the way it scrolls, and no shorter than the view.
    if (horizontal) {
        YGNodeStyleSetWidthAuto(content);
    } else {
        YGNodeStyleSetWidthPercent(content, 100.f);
    }
    if (vertical) {
        YGNodeStyleSetHeightAuto(content);
    } else {
        YGNodeStyleSetHeightPercent(content, 100.f);
    }
    if (inFlow) {
        // The view is as long as the content: a share of what it does not have yet says nothing.
        YGNodeStyleSetMinWidth(content, YGUndefined);
        YGNodeStyleSetMinHeight(content, YGUndefined);
    } else {
        YGNodeStyleSetMinWidthPercent(content, 100.f);
        YGNodeStyleSetMinHeightPercent(content, 100.f);
    }
}

void ScrollView::syncAutomaticContentSize() {
    if (!m_automaticallyAdjustsContentSize) { return; }

    Size size(YGNodeLayoutGetWidth(m_internal->content), YGNodeLayoutGetHeight(m_internal->content));
    if (!allowsHorizontalScroll()) { size.width = getFrame().size.width; }
    if (!allowsVerticalScroll()) { size.height = getFrame().size.height; }

    if (m_contentSize.width == size.width && m_contentSize.height == size.height) { return; }

    m_contentSize = size;
    m_contentOffset = clampedContentOffset(m_contentOffset);
    if (!m_bounces) {
        m_scrollVelocity = Point();
        m_overscrollOffset = Point();
        m_overscrollVelocity = Point();
    }
}

void ScrollView::applyContentOffset() {
    // The corner of the view is this far into the content.
    const Point origin(m_contentOffset.x + m_overscrollOffset.x, m_contentOffset.y + m_overscrollOffset.y);
    const Point before = getBounds().origin;
    if (origin.x == before.x && origin.y == before.y) { return; }
    setBoundsOrigin(origin);
    if (m_onScroll) { m_onScroll(*this); }
}

} // namespace PandaUI
