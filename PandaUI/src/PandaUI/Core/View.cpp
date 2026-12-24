#include "PandaUI/Core/View.hpp"
#include "PandaUI/Core/Theme.hpp"
#include "PandaUI/Runtime/Animator.hpp"
#include "PandaUI/Runtime/Context.hpp"
#include "PandaUI/Rendering/UIRenderer.hpp"
#include "PandaUI/Core/ViewInternal.hpp"

#include <yoga/Yoga.h>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <memory>
#include <stdexcept>
#include <utility>

namespace PandaUI {

namespace {

    const TransactionRef &noTransaction() {
        static const TransactionRef none;
        return none;
    }

    // A frame on whole points, as the layout puts it there: each edge goes to the nearest one. Of a
    // view that says its size (YGNodeTypeText) no part of a point is cut off.
    Rect onWholePoints(Rect frame, bool isText) {
        const auto place = [isText](float start, float size, float &from, float &length) {
            const auto nearest = [](float value) { return std::floor(value + 0.5f); };
            const float end = start + size;
            from = isText ? std::floor(start) : nearest(start);
            const float to = !isText ? nearest(end) : size == std::floor(size) ? std::floor(end) : std::ceil(end);
            length = to - from;
        };
        Rect placed;
        place(frame.origin.x, frame.size.width, placed.origin.x, placed.size.width);
        place(frame.origin.y, frame.size.height, placed.origin.y, placed.size.height);
        return placed;
    }

} // namespace

View::View()
    : View(Rect::zero()) {}

View::View(Rect frame)
    : m_frame(frame)
    , m_offset()
    , m_layout(this)
    , m_layer(this)
    , m_internal(std::make_unique<ViewInternal>())
    , m_superview(nullptr)
    , m_context(nullptr)
    , m_needsLayout(true)
    , m_laidOut(false)
    , m_isHidden(false)
    , m_isCollapsed(false)
    , m_isEnabled(true)
    , m_isFocusable(false)
    , m_isFocused(false)
    , m_isUserInteractionEnabled(true)
    , m_passesPointerThrough(false)
    , m_isHovered(false)
    , m_cursor(Cursor::Inherit)
    , m_themeGeneration(themeGeneration()) { // built against the current theme
    m_internal->ref = YGNodeNew();
    YGNodeSetContext(m_internal->ref, this);
    updateMeasure();
    if (!frame.isZero()) { setFrame(frame); }
}

View::~View() {
    Context::forgetViewInAllContexts(this);
    if (m_presentation) {
        // What still moved the view has nothing to move.
        if (m_context) { m_context->m_animator->cancel(*m_presentation); }
        m_presentation->view = nullptr;
    }
    if (m_superview) { m_superview->detachSubview(this, false); }
    m_context = nullptr; // nothing of a view that is gone comes or goes by a transition
    removeAllSubviews();
    if (m_internal && m_internal->ref) {
        if (m_internal->content) { YGNodeFree(m_internal->content); }
        YGNodeFree(m_internal->ref);
        m_internal->content = nullptr;
        m_internal->ref = nullptr;
    }
}

void View::updateHierarchy(double deltaTime) {
    if (!isShown()) { return; }
    update(deltaTime);
    // By index, holding the child: an update() may add or remove siblings, or remove itself.
    for (size_t i = 0; i < m_subviews.size(); ++i) {
        const std::shared_ptr<View> view = m_subviews[i];
        view->updateHierarchy(deltaTime);
    }
}

void View::setFrame(Rect frame) {
    m_internal->centered = false;
    m_layout.setPositionType(PositionType::Absolute);
    m_layout.setPosition(Edge::Left, frame.origin.x);
    m_layout.setPosition(Edge::Top, frame.origin.y);
    m_layout.setSize(frame.size);
    takeFrame(onWholePoints(frame, YGNodeGetNodeType(m_internal->ref) == YGNodeTypeText));
}

void View::takeFrame(Rect frame) {
    const Rect before = std::exchange(m_frame, frame);
    if (m_laidOut) { frameChanged(before, enteredNow() ? noTransaction() : Animator::currentAnimated()); }
}

void View::frameChanged(Rect before, const TransactionRef &transaction) {
    if (m_context == nullptr || (transaction == nullptr && m_presentation == nullptr)) { return; }
    const bool moved = before.origin.x != m_frame.origin.x || before.origin.y != m_frame.origin.y ||
                       before.size.width != m_frame.size.width || before.size.height != m_frame.size.height;
    if (moved) { m_context->m_animator->frameChanged(*this, before, m_frame, transaction); }
}

void View::setCenter(Point center) {
    m_layout.setPositionType(PositionType::Absolute);
    // The layout is asked for the point itself, and the frame it gives is moved back by half of
    // its size (applyCalculatedLayout): the size is whatever the layout makes it.
    m_layout.setPosition(Edge::Left, center.x);
    m_layout.setPosition(Edge::Top, center.y);
    m_internal->centered = true;
    m_internal->centerX = center.x;
    m_internal->centerY = center.y;
    setNeedsLayout();
    takeFrame(Rect(m_internal->centeredOrigin(m_frame.size), m_frame.size));
}

Point ViewInternal::centeredOrigin(Size size) const {
    return Point(std::round(centerX - size.width * 0.5f), std::round(centerY - size.height * 0.5f));
}

void View::layoutIfNeeded() {
    if (m_context) {
        m_context->layoutIfNeeded();
        return;
    }
    View *top = this;
    while (top->m_superview != nullptr) { top = top->m_superview; }
    for (int pass = 0; pass < Context::LAYOUT_PASSES && top->m_needsLayout; ++pass) { top->calculateLayout(nullptr); }
}

void View::addSubview(std::shared_ptr<View> view) {
    insertSubview(std::move(view), m_subviews.size());
}

void View::insertSubview(std::shared_ptr<View> view, size_t index) {
    assert(view != nullptr && "INVALID NODE");
    // The tree would be a circle, which has no end: thrown in every build, as a UIView does.
    if (isDescendantOf(*view)) {
        throw std::invalid_argument("a view cannot be a subview of itself or of a view inside it");
    }
    if (view->m_superview == this) {
        // Its own subview: only the order changes. It was not taken out, so nothing of it is
        // forgotten, and the layout moves it from where it is.
        const auto it = std::find(m_subviews.begin(), m_subviews.end(), view);
        const size_t from = static_cast<size_t>(it - m_subviews.begin());
        index = std::min(index, m_subviews.size() - 1);
        if (from == index) { return; }
        m_subviews.erase(it);
        m_subviews.insert(m_subviews.begin() + static_cast<std::ptrdiff_t>(index), view);
        YGNodeRemoveChild(m_internal->container(), view->m_internal->ref);
        YGNodeInsertChild(m_internal->container(), view->m_internal->ref, index);
        if (m_presentation) {
            Animator::subviewRemoved(*m_presentation, from);
            Animator::subviewInserted(*m_presentation, index);
        }
        setNeedsLayout();
        return;
    }
    if (view->m_superview) { view->removeFromSuperview(); }
    index = std::min(index, m_subviews.size());
    m_subviews.insert(m_subviews.begin() + static_cast<std::ptrdiff_t>(index), view);
    view->m_superview = this;
    view->setContext(m_context);
    updateMeasure();
    YGNodeInsertChild(m_internal->container(), view->m_internal->ref, index);
    if (m_presentation) { Animator::subviewInserted(*m_presentation, index); }
    setNeedsLayout();
    if (m_context && view->isShown()) {
        m_context->m_animator->appeared(*view, Animator::Change::Subview, Animator::current());
    }
    view->didMoveToSuperview();
}

void View::insertSubviewAbove(std::shared_ptr<View> view, const View &sibling) {
    const auto place = std::find_if(m_subviews.begin(), m_subviews.end(), [&sibling](const auto &subview) {
        return subview.get() == &sibling;
    });
    if (place == m_subviews.end() || view.get() == &sibling) {
        if (view.get() != &sibling) { addSubview(std::move(view)); }
        return;
    }
    size_t index = static_cast<size_t>(place - m_subviews.begin()) + 1;
    // A subview that lies below the sibling leaves its place first: the sibling moves down by one.
    if (view->m_superview == this) {
        const auto own = std::find(m_subviews.begin(), m_subviews.end(), view);
        if (own < place) { index -= 1; }
    }
    insertSubview(std::move(view), index);
}

void View::insertSubviewBelow(std::shared_ptr<View> view, const View &sibling) {
    const auto place = std::find_if(m_subviews.begin(), m_subviews.end(), [&sibling](const auto &subview) {
        return subview.get() == &sibling;
    });
    if (place == m_subviews.end() || view.get() == &sibling) {
        if (view.get() != &sibling) { addSubview(std::move(view)); }
        return;
    }
    size_t index = static_cast<size_t>(place - m_subviews.begin());
    if (view->m_superview == this) {
        const auto own = std::find(m_subviews.begin(), m_subviews.end(), view);
        if (own < place) { index -= 1; }
    }
    insertSubview(std::move(view), index);
}

void View::bringSubviewToFront(const View &view) {
    const auto place = std::find_if(m_subviews.begin(), m_subviews.end(), [&view](const auto &subview) {
        return subview.get() == &view;
    });
    if (place != m_subviews.end()) { insertSubview(*place, m_subviews.size()); }
}

void View::sendSubviewToBack(const View &view) {
    const auto place = std::find_if(m_subviews.begin(), m_subviews.end(), [&view](const auto &subview) {
        return subview.get() == &view;
    });
    if (place != m_subviews.end()) { insertSubview(*place, 0); }
}

bool View::isDescendantOf(const View &view) const {
    for (const View *each = this; each != nullptr; each = each->m_superview) {
        if (each == &view) { return true; }
    }
    return false;
}

std::shared_ptr<View> View::viewWithTag(int tag) {
    if (m_tag == tag) { return shared_from_this(); }
    for (const auto &subview : m_subviews) {
        if (std::shared_ptr<View> found = subview->viewWithTag(tag)) { return found; }
    }
    return nullptr;
}

void View::setContext(Context *context) {
    if (m_context == context) { return; }
    // Out of its window nothing moves the view, and it comes back as a whole: no frame it had
    // there is a place to move from.
    if (m_presentation) {
        if (m_context) { m_context->m_animator->cancel(*m_presentation); }
        m_presentation.reset();
    }
    m_laidOut = false;
    m_context = context;
    // The theme changed while this view was out of the tree (a hidden root, a replaced tab content):
    // it catches up now, before anyone sees it. Each subview checks itself in the recursion.
    if (m_context && m_themeGeneration != themeGeneration()) { restyle(); }
    for (const auto &subview : m_subviews) {
        if (subview) { subview->setContext(context); }
    }
    didMoveToWindow();
}

void View::restyle() {
    m_themeGeneration = themeGeneration();
    themeChanged();
}

void View::removeSubview(std::shared_ptr<View> node) {
    assert(node != nullptr && "INVALID NODE");
    removeSubview(node.get());
}

void View::removeSubview(View *view) {
    assert(view != nullptr && "INVALID NODE");
    detachSubview(view, true);
}

void View::detachSubview(View *view, bool animated) {
    auto it = std::find_if(m_subviews.begin(), m_subviews.end(), [view](const std::shared_ptr<View> &subview) {
        return subview.get() == view;
    });
    if (it == m_subviews.end()) { return; }

    // While it can still be drawn: what it looks like goes by its transition in its place.
    if (animated && m_context && view->isShown()) {
        m_context->m_animator->disappearing(*view, Animator::Change::Subview, Animator::current());
    }
    Context::forgetViewInAllContexts(view);
    YGNodeRemoveChild(m_internal->container(), view->m_internal->ref);
    view->m_superview = nullptr;
    view->setContext(nullptr);
    const std::shared_ptr<View> held = std::move(*it); // it hears of it while it is there
    const size_t index = static_cast<size_t>(it - m_subviews.begin());
    m_subviews.erase(it);
    updateMeasure();
    if (m_presentation) { Animator::subviewRemoved(*m_presentation, index); }
    setNeedsLayout();
    held->didMoveToSuperview();
}

void View::removeAllSubviews() {
    if (m_context) {
        Animator &animator = *m_context->m_animator;
        for (const auto &subview : m_subviews) {
            if (subview->isShown()) { animator.disappearing(*subview, Animator::Change::Subview, Animator::current()); }
        }
    }
    for (const auto &subview : m_subviews) {
        Context::forgetViewInAllContexts(subview.get());
        YGNodeRemoveChild(m_internal->container(), subview->m_internal->ref);
        subview->m_superview = nullptr;
        subview->setContext(nullptr);
    }
    const std::vector<std::shared_ptr<View>> removed = std::exchange(m_subviews, {});
    updateMeasure();
    if (m_presentation) { Animator::subviewsRemoved(*m_presentation); }
    setNeedsLayout();
    for (const auto &subview : removed) { subview->didMoveToSuperview(); }
}

void View::removeFromSuperview() {
    if (!m_superview) { return; }
    m_superview->removeSubview(this);
}

void View::calculateLayout(const TransactionRef &transaction) {
    askForSize();
    YGNodeCalculateLayout(m_internal->ref, YGUndefined, YGUndefined, YGDirectionLTR);
    applyCalculatedLayout(transaction, true);
}

void View::applyCalculatedLayout(const TransactionRef &transaction, bool shown) {
    YGNodeRef thisYogaView = m_internal->ref;
    const Rect before = m_frame;
    m_frame.origin.x = YGNodeLayoutGetLeft(thisYogaView);
    m_frame.origin.y = YGNodeLayoutGetTop(thisYogaView);
    m_frame.size.width = YGNodeLayoutGetWidth(thisYogaView);
    m_frame.size.height = YGNodeLayoutGetHeight(thisYogaView);
    if (m_internal->centered) { m_frame.origin = m_internal->centeredOrigin(m_frame.size); }
    if (m_internal->saysSize) { m_internal->contentSize(m_frame.size.width, m_frame.size.height); }
    m_needsLayout = false;

    const bool wasLaidOut = m_laidOut;
    m_laidOut = shown && !m_isCollapsed;
    if (m_laidOut && !wasLaidOut) { m_enteredIn = m_context ? m_context->m_layoutNumber : 0; }
    // A view that was shown where it was goes to its frame by the animation, and so does what is in
    // it. What comes new comes as a whole: nothing of it moves from a frame it had before.
    const TransactionRef &inner = wasLaidOut && m_laidOut && !enteredNow() ? transaction : noTransaction();
    // What is drawn in the place of the view while it is on its way follows it in any case.
    if (wasLaidOut && m_laidOut) { frameChanged(before, inner); }
    if (m_presentation && m_presentation->membersPending && m_context) {
        // Subviews came or went along this view: where each opens from and closes to is told by
        // the frames the others had and have (Animator::placeMembers).
        std::vector<Rect> framesBefore;
        std::vector<bool> wereLaidOut;
        framesBefore.reserve(m_subviews.size());
        wereLaidOut.reserve(m_subviews.size());
        for (const auto &subview : m_subviews) {
            framesBefore.push_back(subview->m_frame);
            wereLaidOut.push_back(subview->m_laidOut);
        }
        for (const auto &subview : m_subviews) { subview->applyCalculatedLayout(inner, m_laidOut); }
        m_context->m_animator->placeMembers(*this, framesBefore, wereLaidOut);
    } else {
        for (const auto &subview : m_subviews) { subview->applyCalculatedLayout(inner, m_laidOut); }
    }
    layoutSubviews();
}

bool View::enteredNow() const {
    return m_context != nullptr && m_context->m_isLayingOut && m_enteredIn == m_context->m_layoutNumber;
}

void View::setNeedsLayout() {
    m_needsLayout = true;
    setNeedsDisplay();
    if (m_superview) { m_superview->setNeedsLayout(); }
}

void View::setNeedsDisplay() {
    // The "needs redraw" state lives in Context: it owns the draw-list, so a view simply tells the
    // context that the frame is stale. A detached view (without a context) becomes dirty again
    // through setNeedsLayout on re-attach.
    if (m_context) { m_context->setNeedsRedraw(); }
}

void View::propagateThemeChanged() {
    restyle();
    for (size_t i = 0; i < m_subviews.size(); ++i) { // a themeChanged() may rebuild a subtree
        const std::shared_ptr<View> subview = m_subviews[i];
        subview->propagateThemeChanged();
    }
}

void View::propagateSafeAreaInsetsDidChange() {
    safeAreaInsetsDidChange();
    for (size_t i = 0; i < m_subviews.size(); ++i) { // a handler may rebuild a subtree
        const std::shared_ptr<View> subview = m_subviews[i];
        subview->propagateSafeAreaInsetsDidChange();
    }
}

void View::setHidden(bool hidden) {
    if (m_isHidden == hidden) { return; }
    Animator *animator = m_context ? m_context->m_animator.get() : nullptr;
    // While it can still be drawn: what it looks like goes by its transition.
    if (animator && hidden && isShown()) {
        animator->disappearing(*this, Animator::Change::Hidden, Animator::current());
    }
    m_isHidden = hidden;
    if (m_isHidden) { Context::forgetViewInAllContexts(this); }
    if (animator && isShown()) { animator->appeared(*this, Animator::Change::Hidden, Animator::current()); }
    setNeedsDisplay();
}

void View::setCollapsed(bool collapsed) {
    if (m_isCollapsed == collapsed) { return; }
    Animator *animator = m_context ? m_context->m_animator.get() : nullptr;
    if (animator && collapsed && isShown()) {
        animator->disappearing(*this, Animator::Change::Collapsed, Animator::current());
    }
    m_isCollapsed = collapsed;
    m_layout.setDisplay(collapsed ? Display::None : Display::Flex); // marks the layout dirty
    if (m_isCollapsed) { Context::forgetViewInAllContexts(this); }
    if (animator && isShown()) { animator->appeared(*this, Animator::Change::Collapsed, Animator::current()); }
}

void View::setTransition(const Transition &transition) {
    if (transition.isAutomatic()) {
        m_transition.reset();
    } else if (m_transition) {
        *m_transition = transition;
    } else {
        m_transition = std::make_unique<Transition>(transition);
    }
}

void View::setFocusable(bool focusable) {
    if (m_isFocusable == focusable) { return; }
    m_isFocusable = focusable;
    if (!m_isFocusable) { Context::forgetFocusInAllContexts(this); }
}

void View::setUserInteractionEnabled(bool enabled) {
    if (m_isUserInteractionEnabled == enabled) { return; }
    m_isUserInteractionEnabled = enabled;
    if (!m_isUserInteractionEnabled) { Context::forgetViewInAllContexts(this); }
}

void View::setPassesPointerThrough(bool passes) {
    if (m_passesPointerThrough == passes) { return; }
    m_passesPointerThrough = passes;
    if (m_passesPointerThrough) { Context::forgetViewInAllContexts(this); }
}

void View::setAlpha(float alpha) {
    const float before = m_layer.opacity();
    m_layer.setOpacity(alpha);
    const float after = m_layer.opacity();
    if (m_context && after != before) {
        m_context->m_animator->changed(*this, Animator::Channel::Opacity, Rect(before - after, 0.f, 0.f, 0.f));
    }
    if (after <= 0.f) { Context::forgetViewInAllContexts(this); }
}

bool View::showsChanges() const {
    return m_context != nullptr && (m_presentation != nullptr || Animator::currentAnimated() != nullptr);
}

void View::layerColorChanged(bool border, Color before, Color after) {
    if (m_context == nullptr) { return; }
    // Counted with the alpha multiplied in: a color that comes out of nothing keeps its hue.
    const Rect delta(
        before.r * before.a - after.r * after.a,
        before.g * before.a - after.g * after.a,
        before.b * before.a - after.b * after.a,
        before.a - after.a
    );
    m_context->m_animator->changed(*this, border ? Animator::Channel::Border : Animator::Channel::Background, delta);
}

void View::setEnabled(bool enabled) {
    if (m_isEnabled == enabled) { return; }
    m_isEnabled = enabled;
    if (!m_isEnabled) { Context::forgetViewInAllContexts(this); }
    setNeedsDisplay();
}

bool View::canBecomeFocused() const {
    return m_isFocusable && m_isEnabled && isShown() && m_isUserInteractionEnabled && m_layer.opacity() > 0.f;
}

void View::setFocused(bool focused) {
    if (m_isFocused == focused) { return; }
    m_isFocused = focused;
    focusChanged(focused);
    setNeedsDisplay();
}

bool View::becomeFirstResponder() {
    if (m_context == nullptr || !canBecomeFocused()) { return false; }
    m_context->setFocusedView(this);
    return m_isFocused;
}

bool View::resignFirstResponder() {
    if (m_context == nullptr || !m_isFocused) { return false; }
    m_context->setFocusedView(nullptr);
    return !m_isFocused;
}

/* ------------------------------ Transform ------------------------------ */

View::Transform &View::transform() {
    if (!m_transform) { m_transform = std::make_unique<Transform>(); }
    return *m_transform;
}

void View::setOffset(Point offset) {
    if (m_offset.x == offset.x && m_offset.y == offset.y) { return; }
    const Point before = m_offset;
    m_offset = offset;
    if (m_context) {
        m_context->m_animator->changed(
            *this, Animator::Channel::Offset, Rect(before.x - offset.x, before.y - offset.y, 0.f, 0.f)
        );
    }
    setNeedsDisplay();
}

void View::setBoundsOrigin(Point origin) {
    if (m_boundsOrigin.x == origin.x && m_boundsOrigin.y == origin.y) { return; }
    const Point before = m_boundsOrigin;
    m_boundsOrigin = origin;
    if (m_context) {
        m_context->m_animator->changed(
            *this, Animator::Channel::Bounds, Rect(before.x - origin.x, before.y - origin.y, 0.f, 0.f)
        );
    }
    setNeedsDisplay();
}

void View::setScale(float scale) {
    setScale(scale, scale);
}

void View::setScale(float x, float y) {
    const Size before = getScale();
    if (before.width == x && before.height == y) { return; }
    transform().scale = Size(x, y);
    if (m_context) {
        m_context->m_animator->changed(
            *this, Animator::Channel::Scale, Rect(before.width - x, before.height - y, 0.f, 0.f)
        );
    }
    // What is flattened to nothing takes no input.
    if (x == 0.f || y == 0.f) { Context::forgetViewInAllContexts(this); }
    setNeedsDisplay();
}

Size View::getScale() const {
    return m_transform ? m_transform->scale : Size(1.f, 1.f);
}

void View::setRotation(float degrees) {
    const float before = getRotation();
    if (before == degrees) { return; }
    transform().rotation = degrees;
    if (m_context) {
        m_context->m_animator->changed(*this, Animator::Channel::Rotation, Rect(before - degrees, 0.f, 0.f, 0.f));
    }
    setNeedsDisplay();
}

float View::getRotation() const {
    return m_transform ? m_transform->rotation : 0.f;
}

void View::setTransformAnchor(Point anchor) {
    const Point before = getTransformAnchor();
    if (before.x == anchor.x && before.y == anchor.y) { return; }
    transform().anchor = anchor;
    setNeedsDisplay();
}

Point View::getTransformAnchor() const {
    return m_transform ? m_transform->anchor : Point(0.5f, 0.5f);
}

void View::setTransform(const AffineTransform &transform) {
    // (a, b) is where the x axis went and (c, d) the y axis: the length of the first is the
    // scale along x and its direction the rotation; what is left of the second across it is
    // the scale along y, negative for a mirror.
    const float scaleX = std::sqrt(transform.a * transform.a + transform.b * transform.b);
    float degrees = 0.f;
    float scaleY = 0.f;
    if (scaleX > 0.f) {
        degrees = std::atan2(transform.b, transform.a) * 57.29577951308232f;
        scaleY = (transform.a * transform.d - transform.b * transform.c) / scaleX;
    } else {
        scaleY = std::sqrt(transform.c * transform.c + transform.d * transform.d);
        if (scaleY > 0.f) { degrees = std::atan2(-transform.c, transform.d) * 57.29577951308232f; }
    }
    // A transform names a direction and no number of turns: of the rotations that give it, the
    // one nearest to what the view has — a change is shown the short way round, as a UIView
    // shows it (a quarter more four times over is a full turn, not three quarters back).
    degrees += 360.f * std::round((getRotation() - degrees) / 360.f);
    setScale(scaleX, scaleY);
    setRotation(degrees);
    setOffset(Point(transform.tx, transform.ty));
}

AffineTransform View::getTransform() const {
    AffineTransform result;
    if (isTransformed()) { result = AffineTransform::make(m_transform->scale, m_transform->rotation, Point()); }
    result.tx = m_offset.x;
    result.ty = m_offset.y;
    return result;
}

/* ------------------------------ Coordinates ------------------------------ */

AffineTransform View::transformToSuperview() const {
    // The corner of the view in the superview: where the layout put it, with its offset.
    const Point corner(m_frame.origin.x + m_offset.x, m_frame.origin.y + m_offset.y);
    const AffineTransform place =
        AffineTransform::translation(Point(corner.x - m_boundsOrigin.x, corner.y - m_boundsOrigin.y));
    if (!isTransformed()) { return place; }
    const Point about(
        corner.x + m_transform->anchor.x * m_frame.size.width, corner.y + m_transform->anchor.y * m_frame.size.height
    );
    return AffineTransform::make(m_transform->scale, m_transform->rotation, about) * place;
}

AffineTransform View::transformToView(const View *view) const {
    AffineTransform result;
    for (const View *current = this; current != nullptr; current = current->m_superview) {
        if (current == view) { return result; } // the way up led to it
        result = current->transformToSuperview() * result;
    }
    if (view == nullptr) { return result; }
    // Through the window and down. Of a view scaled to nothing no point is its own: the point
    // stays the one of the window.
    const AffineTransform toWindow = view->transformToView(nullptr);
    return toWindow.isInvertible() ? toWindow.inverted() * result : result;
}

bool View::takeFromSuperview(Point &point) const {
    const AffineTransform toSuperview = transformToSuperview();
    if (!toSuperview.isInvertible()) { return false; }
    point = toSuperview.inverted().apply(point);
    return true;
}

Point View::convertPointToView(Point point, const View *view) const {
    return transformToView(view).apply(point);
}

Point View::convertPointFromView(Point point, const View *view) const {
    if (view != nullptr) { return view->convertPointToView(point, this); }
    const AffineTransform toWindow = transformToView(nullptr);
    return toWindow.isInvertible() ? toWindow.inverted().apply(point) : point;
}

Rect View::convertRectToView(Rect rect, const View *view) const {
    return transformToView(view).boundsOf(rect);
}

Rect View::convertRectFromView(Rect rect, const View *view) const {
    if (view != nullptr) { return view->convertRectToView(rect, this); }
    const AffineTransform toWindow = transformToView(nullptr);
    return toWindow.isInvertible() ? toWindow.inverted().boundsOf(rect) : rect;
}

Rect View::getWorldFrame() const {
    return convertRectToView(getBounds(), nullptr);
}

Point View::distanceFromWindow(Point distance) const {
    const AffineTransform toWindow = transformToView(nullptr);
    return toWindow.isInvertible() ? toWindow.inverted().applyToVector(distance) : distance;
}

/* ------------------------------ Hit testing ------------------------------ */

bool View::pointInside(Point point) const {
    const Rect bounds = getBounds();
    return point.x >= bounds.minX() && point.y >= bounds.minY() && point.x <= bounds.maxX() && point.y <= bounds.maxY();
}

View *View::hitTest(Point point) {
    if (!isShown() || !m_isUserInteractionEnabled || m_layer.opacity() <= 0.f) { return nullptr; }
    if (!pointInside(point)) { return nullptr; }

    for (auto it = m_subviews.rbegin(); it != m_subviews.rend(); ++it) {
        Point inSubview = point;
        View *hitView = (*it)->takeFromSuperview(inSubview) ? (*it)->hitTest(inSubview) : nullptr;
        // A disabled view answers for all it holds: nothing in it is the target.
        if (hitView) { return m_isEnabled ? hitView : this; }
    }
    return m_passesPointerThrough ? nullptr : this;
}

/* ------------------------------ Drawing ------------------------------ */

void View::render(Point parentOrigin) {
    if (!m_context) { return; }
    UIRenderer &renderer = m_context->getRenderer();
    const Presentation *shown = m_presentation.get();
    if (shown != nullptr && shown->picture) {
        // It is not shown anymore and is still on its way out: what it looked like is drawn.
        Animator::drawPicture(renderer, *shown, parentOrigin);
        return;
    }
    if (!isShown()) { return; }

    // The view is where the model has it; while it is on its way there, what the animations
    // still owe is added (Presentation).
    float opacity = m_layer.opacity();
    Rect frame(
        parentOrigin.x + m_frame.origin.x + m_offset.x,
        parentOrigin.y + m_frame.origin.y + m_offset.y,
        m_frame.size.width,
        m_frame.size.height
    );
    Size scale = getScale();
    float rotation = getRotation();
    if (shown != nullptr) {
        opacity = std::clamp(opacity + shown->opacity, 0.f, 1.f);
        scale.width += shown->scale.width;
        scale.height += shown->scale.height;
        rotation += shown->rotation;
    }
    if (opacity <= 0.f || scale.width == 0.f || scale.height == 0.f) { return; } // nothing of it is seen

    bool clipped = false;
    if (shown != nullptr) {
        frame.origin.x += shown->offset.x;
        frame.origin.y += shown->offset.y;
        if (shown->clips) {
            // A view that comes or goes is uncovered and covered by a clip given in its superview.
            Rect clip = shown->clipIsFrame ? frame : shown->clipRest;
            if (!shown->clipIsFrame) {
                clip.origin.x += parentOrigin.x;
                clip.origin.y += parentOrigin.y;
            }
            clip.origin.x += shown->clip.origin.x;
            clip.origin.y += shown->clip.origin.y;
            clip.size.width = std::max(0.f, clip.size.width + shown->clip.size.width);
            clip.size.height = std::max(0.f, clip.size.height + shown->clip.size.height);
            renderer.pushClipRect(clip);
            clipped = true;
        }
        frame.origin.x += shown->frame.origin.x;
        frame.origin.y += shown->frame.origin.y;
        frame.size.width = std::max(0.f, frame.size.width + shown->frame.size.width);
        frame.size.height = std::max(0.f, frame.size.height + shown->frame.size.height);
    }
    // The view is drawn as it is laid out; the renderer scales and turns what is drawn, about
    // the anchor of the view — its layer, what it draws, its subviews and their clips.
    const bool transformed = scale.width != 1.f || scale.height != 1.f || rotation != 0.f;
    if (transformed) {
        const Point anchor = getTransformAnchor();
        const Point about(frame.origin.x + anchor.x * frame.size.width, frame.origin.y + anchor.y * frame.size.height);
        renderer.pushTransform(AffineTransform::make(scale, rotation, about));
    }
    // The opacity is of the whole view: its layer, what it draws and its subviews.
    const bool fades = opacity < 1.f;
    if (fades) { renderer.pushOpacity(opacity); }
    renderBody(frame);
    if (fades) { renderer.popOpacity(); }
    if (transformed) { renderer.popTransform(); }
    if (clipped) { renderer.popClipRect(); }
}

void View::renderBody(Rect frame) {
    UIRenderer &renderer = m_context->getRenderer();
    bool pushedClip = false;
    if (m_layer.masksToBounds()) {
        // Corner radii round the clip (masksToBounds), each corner its own.
        const CornerRadii radii = m_layer.cornerRadii();
        if (!radii.isZero()) {
            renderer.pushClipRoundedRect(frame, radii);
        } else {
            renderer.pushClipRect(frame);
        }
        pushedClip = true;
    }

    // The colors of the layer with what the animations still owe them.
    const Presentation *shown = m_presentation.get();
    m_layer.draw(renderer, frame, shown ? shown->background : nullptr, shown ? shown->border : nullptr);

    // What the view draws and its subviews are in its own coordinates: at the corner of `frame` is
    // the point its bounds start at — the content offset of a scroll view.
    Point corner = m_boundsOrigin;
    if (shown != nullptr) {
        corner.x += shown->bounds.x;
        corner.y += shown->bounds.y;
    }
    const Point origin(frame.origin.x - corner.x, frame.origin.y - corner.y);
    renderer.pushTransform(AffineTransform::translation(origin));
    draw(Rect(corner, frame.size));
    renderer.popTransform();

    if (shown == nullptr || shown->orphans.empty()) {
        for (const auto &subview : m_subviews) { subview->render(origin); }
    } else {
        // What the subviews that were removed looked like lies where they were among the rest.
        const size_t count = m_subviews.size();
        for (size_t index = 0; index <= count; ++index) {
            for (const Presentation::Orphan &orphan : shown->orphans) {
                if (index < count ? orphan.index == index : orphan.index >= count) {
                    Animator::drawPicture(renderer, *orphan.presentation, origin);
                }
            }
            if (index < count) { m_subviews[index]->render(origin); }
        }
    }
    if (pushedClip) { renderer.popClipRect(); }
}

} // namespace PandaUI
