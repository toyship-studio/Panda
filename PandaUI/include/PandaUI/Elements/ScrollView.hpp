#pragma once

#include "PandaUI/Core/View.hpp"

#include <functional>
#include <vector>

namespace PandaUI {

enum class ScrollDirection {
    Vertical,
    Horizontal,
    Both,
};

// A window onto a content that may be larger than it: its subviews. They are laid out as those of
// any view — layout() has the padding, the gap, the direction of a scroll view —, in an area as
// wide as the view and as long as they need, but no shorter than the view (of one that scrolls
// down; the other way round of one that scrolls sideways): what does not fit scrolls, and what
// does may be centered in the view or fill it.
//
// Its own coordinates are those of the content, as of a UIScrollView: what is scrolled keeps its
// place in them, and getBounds() starts at the content offset — so a point of an event
// (PointerEvent::locationInView) is a point of the content.
class ScrollView : public View {
public:
    using ScrollCallback = std::function<void(ScrollView &)>;

    ScrollView();

    // The size of that area. It follows the subviews; set by hand, it is the size that was set and
    // follows them no more (setAutomaticallyAdjustsContentSize gives it back to them).
    void setContentSize(Size size);
    Size getContentSize() const {
        return m_contentSize;
    }
    void setAutomaticallyAdjustsContentSize(bool automaticallyAdjustsContentSize);
    bool automaticallyAdjustsContentSize() const {
        return m_automaticallyAdjustsContentSize;
    }
    // Before the first layout the content size is unknown and the offset is clamped to 0 —
    // the request is remembered and applied once the content is measured (restoring
    // the scroll position of a recreated panel).
    // `animated` — the content goes there on its way (the setContentOffset(_:animated:) of a
    // UIScrollView); the offset itself is the new one at once.
    void setContentOffset(Point offset);
    void setContentOffset(Point offset, bool animated);
    Point getContentOffset() const {
        return m_contentOffset;
    }
    // Scrolls as little as it takes for a rectangle of the content to be in sight — the frame of a
    // view added to it, or what convertRectToView makes of one that lies deeper; what is taller
    // than the view shows its top. true — the offset has changed. `animated` — as setContentOffset.
    bool scrollRectToVisible(Rect rect);
    bool scrollRectToVisible(Rect rect, bool animated);
    // Called when the content has moved, whatever moved it: a finger, a wheel, the speed it was
    // thrown with, setContentOffset, a layout that left less to scroll (the scrollViewDidScroll of
    // a UIScrollView). getContentOffset() is where it is now, and getBounds() starts there with
    // the pull past an end counted in.
    void setOnScroll(ScrollCallback callback);
    void setScrollEnabled(bool enabled) {
        m_scrollEnabled = enabled;
    }
    bool isScrollEnabled() const {
        return m_scrollEnabled;
    }
    void setScrollDirection(ScrollDirection direction);
    ScrollDirection getScrollDirection() const {
        return m_scrollDirection;
    }
    // The view as long as its content along the axis it scrolls, and no longer than its layout lets
    // it be — a max size of its own, or a parent with less room (the view gives way: flexShrink 1).
    // Only what does not fit scrolls, as in a box of a web page with overflow: auto: a popover, a
    // dialog, a form of a length nobody knows in advance. The content then takes part in the layout
    // of the view instead of lying over it. Off (the default): the view is as large as its layout
    // makes it, and the content does not count — a panel. One axis and an automatic content size
    // only: a view that scrolls both ways, or one given its content size, does not size to it.
    void setSizesToContent(bool sizesToContent);
    bool sizesToContent() const {
        return m_sizesToContent;
    }
    void setBounces(bool bounces);
    bool getBounces() const {
        return m_bounces;
    }

    bool pointerDown(PointerEvent &event) override;
    bool pointerMove(PointerEvent &event) override;
    bool pointerUp(PointerEvent &event) override;
    bool takesTouch(const PointerEvent &event, Point moved) override;
    void interactionCancelled() override;
    bool scroll(ScrollEvent &event) override;
    void update(double deltaTime) override;

protected:
    void layoutSubviews() override;

private:
    struct ScrollResult {
        bool moved = false;
        bool createdOverscroll = false;
    };

    Size m_contentSize;
    Point m_contentOffset;
    Point m_pendingContentOffset;
    bool m_hasPendingContentOffset = false;
    Point m_scrollVelocity;
    Point m_overscrollOffset;
    Point m_overscrollVelocity;
    // Where the pointer that drags was in its last moments, in the window: the speed the content
    // goes on with when it is let go.
    struct DragPoint {
        double time = 0.0;
        Point position;
    };
    std::vector<DragPoint> m_dragPath;
    ScrollCallback m_onScroll;
    int m_dragPointerId;
    ScrollDirection m_scrollDirection;
    bool m_scrollEnabled;
    bool m_bounces;
    bool m_automaticallyAdjustsContentSize;
    bool m_sizesToContent = false;
    bool m_isDragging;
    bool m_isScrollGestureActive;
    bool m_ignoreMomentumUntilNextGesture;

    bool allowsHorizontalScroll() const;
    bool allowsVerticalScroll() const;
    float maxContentOffsetX();
    float maxContentOffsetY();
    bool hasOverscroll() const;
    bool hasScrollVelocity() const;
    Point clampedContentOffset(Point offset);
    ScrollResult
    applyScrollAxis(float &offset, float &overscroll, float &velocity, float delta, float maxOffset, bool isEnabled);
    ScrollResult scrollBy(Point delta);
    Point scrollDelta(const ScrollEvent &event) const; // the way a wheel asks the content to go
    bool canScrollBy(Point delta);                     // the offset has room that way
    bool leavesToOuter(const ScrollEvent &event, Point delta);
    void beginDrag(const PointerEvent &event);
    Point dragVelocity(double releaseTime) const; // of the content, in points a second
    void setContentOffsetInternal(Point offset);
    void updateScrollVelocityAxis(float &velocity, double deltaTime);
    void updateOverscrollAxis(float &overscroll, float &velocity, double deltaTime);
    void updateContentLayout();
    void syncAutomaticContentSize();
    void applyContentOffset();
};

} // namespace PandaUI
