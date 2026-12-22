#include "PandaUI/Core/View.hpp"
#include "PandaUI/Core/Theme.hpp"
#include "PandaUI/Runtime/Animator.hpp"
#include "PandaUI/Runtime/Context.hpp"
#include "PandaUI/Rendering/UIRenderer.hpp"
#include "PandaUI/Core/ViewInternal.hpp"

#include <yoga/Yoga.h>

#include <algorithm>
#include <cassert>
#include <memory>

namespace PandaUI {

namespace {

    float resolveMeasuredSize(float measured, float available, YGMeasureMode mode) {
        switch (mode) {
            case YGMeasureModeExactly:
                return available;
            case YGMeasureModeAtMost:
                return std::min(measured, available);
            case YGMeasureModeUndefined:
                return measured;
        }
        return measured;
    }

    YGSize
    measureView(YGNodeConstRef node, float width, YGMeasureMode widthMode, float height, YGMeasureMode heightMode) {
        auto *view = static_cast<View *>(YGNodeGetContext(node));
        if (!view) { return {0.f, 0.f}; }

        Size availableSize;
        availableSize.width = widthMode == YGMeasureModeUndefined ? 0.f : width;
        availableSize.height = heightMode == YGMeasureModeUndefined ? 0.f : height;

        const Size measuredSize = view->intrinsicContentSize(availableSize);
        return {
            resolveMeasuredSize(measuredSize.width, width, widthMode),
            resolveMeasuredSize(measuredSize.height, height, heightMode),
        };
    }

} // namespace

View::View()
    : View(Rect::zero()) {}

View::View(Rect frame)
    : m_frame(frame)
    , m_frameOffset()
    , m_layout(this)
    , m_surface(this)
    , m_internal(std::make_unique<ViewInternal>())
    , m_superview(nullptr)
    , m_context(nullptr)
    , m_needsLayout(true)
    , m_laidOut(false)
    , m_enteredNow(false)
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
    configureYogaNode();
    if (frame.size.width != 0.f || frame.size.height != 0.f) { layoutSetSize(frame.size); }
    if (frame.origin.x != 0.f || frame.origin.y != 0.f) { layoutSetOrigin(frame.origin); }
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
        YGNodeFree(m_internal->ref);
        m_internal->ref = nullptr;
    }
}

void View::updateHierarchy(double deltaTime) {
    if (isHidden()) { return; }
    update(deltaTime);
    // By index, holding the child: an update() may add or remove siblings, or remove itself.
    for (size_t i = 0; i < m_subviews.size(); ++i) {
        const std::shared_ptr<View> view = m_subviews[i];
        view->updateHierarchy(deltaTime);
    }
}

void View::layoutSetSize(Size size) {
    m_layout.setSize(size);
}

void View::layoutSetOrigin(Point point) {
    m_layout.setPosition(Edge::Left, Length::points(point.x));
    m_layout.setPosition(Edge::Top, Length::points(point.y));
}

void View::layoutSetAbsolute() {
    m_layout.setPositionType(PositionType::Absolute);
}

void View::layoutSetInsetsFromParent(EdgeInsets insets) {
    m_layout.setInsets(insets);
}

void View::addSubview(std::shared_ptr<View> view) {
    insertSubview(std::move(view), m_subviews.size());
}

void View::insertSubview(std::shared_ptr<View> view, size_t index) {
    assert(view != nullptr && "INVALID NODE");
    assert(view.get() != this && "VIEW CANNOT BE ADDED TO ITSELF");
    // A measure-leaf cannot have children: a view with an intrinsic content size (Label/TextField, etc.)
    // installs a Yoga measure function, and Yoga forbids children on such nodes. Without this assert the
    // result is an obscure runtime crash std::logic_error("Nodes with measure functions cannot have children")
    // when the child is inserted below (YGNodeInsertChild). Icons/accessories/chips go into a wrapper
    // container, not into the field.
    assert(
        !(m_internal && m_internal->usesIntrinsicContentSize) &&
        "VIEW WITH INTRINSIC CONTENT SIZE (measure-leaf: Label/TextField) CANNOT HAVE CHILDREN — wrap it in a container view"
    );
    if (view->m_superview == this) {
        // Its own subview: only the order changes. It was not taken out, so nothing of it is
        // forgotten, and the layout moves it from where it is.
        const auto it = std::find(m_subviews.begin(), m_subviews.end(), view);
        const size_t from = static_cast<size_t>(it - m_subviews.begin());
        index = std::min(index, m_subviews.size() - 1);
        if (from == index) { return; }
        m_subviews.erase(it);
        m_subviews.insert(m_subviews.begin() + static_cast<std::ptrdiff_t>(index), view);
        YGNodeRemoveChild(m_internal->ref, view->m_internal->ref);
        YGNodeInsertChild(m_internal->ref, view->m_internal->ref, index);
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
    YGNodeInsertChild(m_internal->ref, view->m_internal->ref, index);
    if (m_presentation) { Animator::subviewInserted(*m_presentation, index); }
    setNeedsLayout();
    if (m_context && !view->isHidden()) {
        Animator &animator = *m_context->m_animator;
        animator.appeared(*view, Animator::Change::Subview, animator.current());
    }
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
    m_enteredNow = false;
    m_context = context;
    // The theme changed while this view was out of the tree (a hidden root, a replaced tab content):
    // it catches up now, before anyone sees it. Each subview checks itself in the recursion.
    if (m_context && m_themeGeneration != themeGeneration()) { restyle(); }
    for (const auto &subview : m_subviews) {
        if (subview) { subview->setContext(context); }
    }
    if (m_context) { contextAttached(); }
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
    if (animated && m_context && !view->isHidden()) {
        Animator &animator = *m_context->m_animator;
        animator.disappearing(*view, Animator::Change::Subview, animator.current());
    }
    Context::forgetViewInAllContexts(view);
    YGNodeRemoveChild(m_internal->ref, view->m_internal->ref);
    view->m_superview = nullptr;
    view->setContext(nullptr);
    const size_t index = static_cast<size_t>(it - m_subviews.begin());
    m_subviews.erase(it);
    if (m_presentation) { Animator::subviewRemoved(*m_presentation, index); }
    setNeedsLayout();
}

void View::removeAllSubviews() {
    if (!m_internal || !m_internal->ref) {
        for (auto &subview : m_subviews) {
            if (!subview) { continue; }
            subview->m_superview = nullptr;
            subview->setContext(nullptr);
        }
        m_subviews.clear();
        return;
    }

    if (m_context) {
        Animator &animator = *m_context->m_animator;
        for (const auto &subview : m_subviews) {
            if (subview && !subview->isHidden()) {
                animator.disappearing(*subview, Animator::Change::Subview, animator.current());
            }
        }
    }
    for (auto &subview : m_subviews) {
        if (subview) { Context::forgetViewInAllContexts(subview.get()); }
        if (subview && subview->m_internal && subview->m_internal->ref) {
            YGNodeRemoveChild(m_internal->ref, subview->m_internal->ref);
        }
        if (subview) {
            subview->m_superview = nullptr;
            subview->setContext(nullptr);
        }
    }
    m_subviews.clear();
    if (m_presentation) { Animator::subviewsRemoved(*m_presentation); }
    setNeedsLayout();
}

void View::removeFromSuperview() {
    if (!m_superview) { return; }
    m_superview->removeSubview(this);
}

void View::calculateLayout(const Animation *animation) {
    YGNodeCalculateLayout(m_internal->ref, YGUndefined, YGUndefined, YGDirectionLTR);
    applyCalculatedLayout(animation, true);
}

void View::applyCalculatedLayout(const Animation *animation, bool shown) {
    YGNodeRef thisYogaView = m_internal->ref;
    const Rect before = m_frame;
    m_frame.origin.x = YGNodeLayoutGetLeft(thisYogaView);
    m_frame.origin.y = YGNodeLayoutGetTop(thisYogaView);
    m_frame.size.width = YGNodeLayoutGetWidth(thisYogaView);
    m_frame.size.height = YGNodeLayoutGetHeight(thisYogaView);
    m_needsLayout = false;

    const bool wasLaidOut = m_laidOut;
    m_laidOut = shown && !m_isCollapsed;
    m_enteredNow = m_laidOut && !wasLaidOut;
    // A view that was shown where it was goes to its frame by the animation; what is drawn in
    // its place while it is on its way follows it with no animation as well.
    const bool stays = wasLaidOut && m_laidOut;
    if (stays && m_context && (animation != nullptr || m_presentation)) {
        const bool moved = before.origin.x != m_frame.origin.x || before.origin.y != m_frame.origin.y ||
                           before.size.width != m_frame.size.width || before.size.height != m_frame.size.height;
        if (moved) { m_context->m_animator->frameChanged(*this, before, m_frame, animation); }
    }
    // What comes new comes as a whole: nothing in it moves from a frame it had before.
    const Animation *inner = stays ? animation : nullptr;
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
    viewDidCalculateLayout();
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

void View::propagateSafeAreaInsetsChanged() {
    safeAreaInsetsChanged();
    for (size_t i = 0; i < m_subviews.size(); ++i) { // a handler may rebuild a subtree
        const std::shared_ptr<View> subview = m_subviews[i];
        subview->propagateSafeAreaInsetsChanged();
    }
}

void View::setHidden(bool hidden) {
    if (m_isHidden == hidden) { return; }
    Animator *animator = m_context ? m_context->m_animator.get() : nullptr;
    // While it can still be drawn: what it looks like goes by its transition.
    if (animator && hidden && !isHidden()) {
        animator->disappearing(*this, Animator::Change::Hidden, animator->current());
    }
    m_isHidden = hidden;
    if (m_isHidden) { Context::forgetViewInAllContexts(this); }
    if (animator && !isHidden()) { animator->appeared(*this, Animator::Change::Hidden, animator->current()); }
    setNeedsDisplay();
}

void View::setCollapsed(bool collapsed) {
    if (m_isCollapsed == collapsed) { return; }
    Animator *animator = m_context ? m_context->m_animator.get() : nullptr;
    if (animator && collapsed && !isHidden()) {
        animator->disappearing(*this, Animator::Change::Collapsed, animator->current());
    }
    m_isCollapsed = collapsed;
    m_layout.setDisplay(collapsed ? Display::None : Display::Flex); // marks the layout dirty
    if (m_isCollapsed) { Context::forgetViewInAllContexts(this); }
    if (animator && !isHidden()) { animator->appeared(*this, Animator::Change::Collapsed, animator->current()); }
}

void View::animate(const Animation &animation, const std::function<void()> &changes) {
    if (m_context) {
        m_context->animate(animation, changes);
    } else if (changes) {
        changes();
    }
}

void View::setTransition(const Transition &transition) {
    if (transition.kind == Transition::Kind::Automatic && !transition.hasAnimation) {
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

void View::setUsesIntrinsicContentSize(bool usesIntrinsicContentSize) {
    if (!m_internal) { return; }
    // The flip side of the same restriction: a node cannot be made a measure-leaf if it already has
    // children (Yoga would install the measure function on a node with children → the same
    // std::logic_error). A measure-leaf is a leaf.
    assert(
        !(usesIntrinsicContentSize && !m_subviews.empty()) &&
        "VIEW WITH CHILDREN CANNOT BECOME A MEASURE-LEAF (intrinsic content size) — measure-leaf must stay a leaf"
    );
    m_internal->usesIntrinsicContentSize = usesIntrinsicContentSize;
    configureYogaNode();
    invalidateIntrinsicContentSize();
}

void View::invalidateIntrinsicContentSize() {
    if (m_internal && m_internal->ref && YGNodeHasMeasureFunc(m_internal->ref)) { YGNodeMarkDirty(m_internal->ref); }
    setNeedsLayout();
}

void View::configureYogaNode() {
    if (!m_internal || !m_internal->ref) { return; }
    YGNodeSetContext(m_internal->ref, this);
    YGNodeSetMeasureFunc(m_internal->ref, m_internal->usesIntrinsicContentSize ? measureView : nullptr);
}

void View::setOpacity(float opacity) {
    const float before = m_surface.opacity();
    m_surface.setOpacity(opacity);
    if (m_context && m_surface.opacity() != before) {
        Animator &animator = *m_context->m_animator;
        if (const Animation *animation = animator.current()) {
            animator.opacityChanged(*this, before - m_surface.opacity(), *animation);
        }
    }
    if (m_surface.opacity() <= 0.f) { Context::forgetViewInAllContexts(this); }
}

void View::setEnabled(bool enabled) {
    if (m_isEnabled == enabled) { return; }
    m_isEnabled = enabled;
    enabledChanged(enabled);
    if (!m_isEnabled) { Context::forgetViewInAllContexts(this); }
    setNeedsDisplay();
}

bool View::canBecomeFocused() const {
    return m_isFocusable && m_isEnabled && !isHidden() && m_isUserInteractionEnabled && m_surface.opacity() > 0.f;
}

void View::setFocused(bool focused) {
    if (m_isFocused == focused) { return; }
    m_isFocused = focused;
    focusChanged(focused);
    setNeedsDisplay();
}

Rect View::getWorldFrame() const {
    Rect result = m_frame;
    result.origin.x += m_frameOffset.x;
    result.origin.y += m_frameOffset.y;
    const View *parent = m_superview;
    while (parent) {
        result.origin.x += parent->m_frame.origin.x + parent->m_frameOffset.x;
        result.origin.y += parent->m_frame.origin.y + parent->m_frameOffset.y;
        parent = parent->m_superview;
    }
    return result;
}

bool View::pointInside(Point windowPosition) const {
    Rect frame = getWorldFrame();
    return windowPosition.x >= frame.origin.x && windowPosition.y >= frame.origin.y &&
           windowPosition.x <= frame.origin.x + frame.size.width &&
           windowPosition.y <= frame.origin.y + frame.size.height;
}

View *View::hitTest(Point windowPosition) {
    if (isHidden() || !m_isUserInteractionEnabled || m_surface.opacity() <= 0.f) { return nullptr; }
    if (!pointInside(windowPosition)) { return nullptr; }

    for (auto it = m_subviews.rbegin(); it != m_subviews.rend(); ++it) {
        View *hitView = (*it)->hitTest(windowPosition);
        // A disabled view answers for all it holds: nothing in it is the target.
        if (hitView) { return m_isEnabled ? hitView : this; }
    }
    return m_passesPointerThrough ? nullptr : this;
}

void View::render(Point parentOrigin) {
    if (!m_context) { return; }
    UIRenderer &renderer = m_context->getRenderer();
    const Presentation *shown = m_presentation.get();
    if (shown != nullptr && shown->picture) {
        // It is not shown anymore and is still on its way out: what it looked like is drawn.
        Animator::drawPicture(renderer, *shown, parentOrigin);
        return;
    }
    if (isHidden()) { return; }

    // The view is where the model has it; while it is on its way there, what the animations
    // still owe is added (Presentation).
    float opacity = m_surface.opacity();
    Rect frame(
        parentOrigin.x + m_frame.origin.x + m_frameOffset.x,
        parentOrigin.y + m_frame.origin.y + m_frameOffset.y,
        m_frame.size.width,
        m_frame.size.height
    );
    bool clipped = false;
    if (shown != nullptr) {
        opacity = std::clamp(opacity + shown->opacity, 0.f, 1.f);
        if (opacity <= 0.f) { return; }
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
    } else if (opacity <= 0.f) {
        return;
    }
    // The opacity is of the whole view: its surface, what it draws and its subviews.
    const bool fades = opacity < 1.f;
    if (fades) { renderer.pushOpacity(opacity); }
    renderBody(frame);
    if (fades) { renderer.popOpacity(); }
    if (clipped) { renderer.popClipRect(); }
}

void View::renderBody(Rect frame) {
    UIRenderer &renderer = m_context->getRenderer();
    bool pushedClip = false;
    if (m_surface.clipsToBounds()) {
        // Corner radii round the clip (masksToBounds), each corner its own.
        const CornerRadii radii = m_surface.cornerRadii();
        if (!radii.isZero()) {
            renderer.pushClipRoundedRect(frame, radii);
        } else {
            renderer.pushClipRect(frame);
        }
        pushedClip = true;
    }

    m_surface.draw(renderer, frame);

    draw(frame);

    const Presentation *shown = m_presentation.get();
    if (shown == nullptr || shown->orphans.empty()) {
        for (const auto &subview : m_subviews) { subview->render(frame.origin); }
    } else {
        // What the subviews that were removed looked like lies where they were among the rest.
        const size_t count = m_subviews.size();
        for (size_t index = 0; index <= count; ++index) {
            for (const Presentation::Orphan &orphan : shown->orphans) {
                if (index < count ? orphan.index == index : orphan.index >= count) {
                    Animator::drawPicture(renderer, *orphan.presentation, frame.origin);
                }
            }
            if (index < count) { m_subviews[index]->render(frame.origin); }
        }
    }
    if (pushedClip) { renderer.popClipRect(); }
}

void View::setFrameOffset(Point offset) {
    if (m_frameOffset.x == offset.x && m_frameOffset.y == offset.y) { return; }
    const Point before = m_frameOffset;
    m_frameOffset = offset;
    if (m_context) {
        Animator &animator = *m_context->m_animator;
        if (const Animation *animation = animator.current()) {
            animator.offsetChanged(*this, Point(before.x - offset.x, before.y - offset.y), *animation);
        }
    }
    setNeedsDisplay();
}

} // namespace PandaUI
