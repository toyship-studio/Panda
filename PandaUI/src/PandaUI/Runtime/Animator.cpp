#include "PandaUI/Runtime/Animator.hpp"

#include "PandaUI/Core/View.hpp"
#include "PandaUI/Core/ViewInternal.hpp"
#include "PandaUI/Rendering/UIRenderer.hpp"
#include "PandaUI/Runtime/Context.hpp"

#include <yoga/Yoga.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace PandaUI {

namespace {

    constexpr float STILL = 0.01f; // a difference smaller than this, in points, is no motion

    Rect difference(const Rect &a, const Rect &b) {
        return Rect(
            a.origin.x - b.origin.x, a.origin.y - b.origin.y, a.size.width - b.size.width, a.size.height - b.size.height
        );
    }

    Rect movedBy(Point by) {
        return Rect(by.x, by.y, 0.f, 0.f);
    }

    bool isStill(const Rect &delta) {
        return std::abs(delta.origin.x) < STILL && std::abs(delta.origin.y) < STILL &&
               std::abs(delta.size.width) < STILL && std::abs(delta.size.height) < STILL;
    }

    // Of two ways an edge may go, the shorter.
    float shorter(float a, float b) {
        return std::abs(a) <= std::abs(b) ? a : b;
    }

    void addShare(Rect &sum, const Rect &delta, float share) {
        sum.origin.x += delta.origin.x * share;
        sum.origin.y += delta.origin.y * share;
        sum.size.width += delta.size.width * share;
        sum.size.height += delta.size.height * share;
    }

} // namespace

Animator::Animator(Context &context)
    : m_context(context) {}

Animator::~Animator() = default;

void Animator::apply(Presentation &presentation, Channel channel, const Rect &delta, float share) {
    switch (channel) {
        case Channel::Frame:
            addShare(presentation.frame, delta, share);
            break;
        case Channel::Offset:
            presentation.offset.x += delta.origin.x * share;
            presentation.offset.y += delta.origin.y * share;
            break;
        case Channel::Opacity:
            presentation.opacity += delta.origin.x * share;
            break;
        case Channel::Clip:
            addShare(presentation.clip, delta, share);
            break;
    }
}

Rect Animator::placeOf(const View &view) {
    return Rect(
        view.m_frame.origin.x + view.m_frameOffset.x,
        view.m_frame.origin.y + view.m_frameOffset.y,
        view.m_frame.size.width,
        view.m_frame.size.height
    );
}

bool Animator::isInFlow(const View &view) {
    return YGNodeStyleGetPositionType(view.m_internal->ref) != YGPositionTypeAbsolute;
}

bool Animator::flowsAlong(const View &parent, bool &vertical) {
    const YGNodeConstRef node = parent.m_internal->ref;
    if (YGNodeStyleGetFlexWrap(node) != YGWrapNoWrap) { return false; }
    const YGFlexDirection direction = YGNodeStyleGetFlexDirection(node);
    if (direction != YGFlexDirectionColumn && direction != YGFlexDirectionRow) { return false; }
    vertical = direction == YGFlexDirectionColumn;
    return true;
}

void Animator::push(const Animation &animation) {
    m_stack.push_back(animation);
}

void Animator::pop() {
    if (!m_stack.empty()) { m_stack.pop_back(); }
}

std::shared_ptr<Presentation> Animator::presentationOf(View &view) {
    if (!view.m_presentation) {
        view.m_presentation = std::make_shared<Presentation>();
        view.m_presentation->view = &view;
    }
    return view.m_presentation;
}

void Animator::add(
    const std::shared_ptr<Presentation> &target, Channel channel, Rect delta, const Animation &animation
) {
    Run run;
    run.target = target;
    run.channel = channel;
    run.delta = delta;
    run.animation = animation;
    m_runs.push_back(std::move(run));
    target->running += 1;
    // Shown whole from this moment: a picture taken before the next step sees it.
    apply(*target, channel, delta, 1.f);
    m_moved = true;
    m_context.setNeedsRedraw();
}

bool Animator::canShow(const View &view) const {
    if (!animationsEnabled() || m_takingPicture || m_context.m_isRendering || m_context.m_isLayingOut) { return false; }
    for (const View *above = view.m_superview; above != nullptr; above = above->m_superview) {
        if (above->isHidden() || !above->m_laidOut) { return false; }
    }
    return true;
}

Way Animator::wayOf(const View &view, Change change, bool hasAmbient) const {
    switch (view.m_transition ? view.m_transition->kind : Transition::Kind::Automatic) {
        case Transition::Kind::None:
            return Way::None;
        case Transition::Kind::Fade:
            return Way::Fade;
        case Transition::Kind::Move:
            return Way::Move;
        case Transition::Kind::Reveal:
            return Way::Reveal;
        case Transition::Kind::Automatic:
            break;
    }
    // By itself a view fades. In the flow of its superview it opens and closes — inside an
    // animate(), which moves its neighbours as well.
    if (!hasAmbient || (change != Change::Collapsed && change != Change::Subview)) { return Way::Fade; }
    const View *parent = view.m_superview;
    bool vertical = true;
    return parent != nullptr && isInFlow(view) && flowsAlong(*parent, vertical) ? Way::Flow : Way::Fade;
}

void Animator::frameChanged(View &view, Rect before, Rect after, const Animation *animation) {
    const Rect delta = difference(before, after);
    Presentation *shown = view.m_presentation.get();
    if (shown != nullptr) {
        // What is drawn in the place of the view goes where the view went.
        if (shown->picture) {
            shown->pictureShift.x -= delta.origin.x;
            shown->pictureShift.y -= delta.origin.y;
        }
        if (shown->clips && !shown->clipIsFrame) {
            shown->clipRest.origin.x -= delta.origin.x;
            shown->clipRest.origin.y -= delta.origin.y;
        }
    }
    if (animation == nullptr || animation->duration() <= 0.f || !animationsEnabled() || isStill(delta)) { return; }
    if (view.m_isHidden && !(shown != nullptr && shown->picture)) { return; } // nothing of it is drawn
    const std::shared_ptr<Presentation> presentation = presentationOf(view);
    add(presentation, Channel::Frame, delta, *animation);
    if (presentation->clips) {
        add(presentation, Channel::Clip, presentation->clipIsFrame ? delta : movedBy(delta.origin), *animation);
    }
}

void Animator::offsetChanged(View &view, Point delta, const Animation &animation) {
    // A view that got its first frame in the layout being made is placed, not moved.
    if (!animationsEnabled() || animation.duration() <= 0.f || !view.m_laidOut ||
        (view.m_enteredNow && m_context.m_isLayingOut)) {
        return;
    }
    if (std::abs(delta.x) < STILL && std::abs(delta.y) < STILL) { return; }
    add(presentationOf(view), Channel::Offset, movedBy(delta), animation);
}

void Animator::opacityChanged(View &view, float delta, const Animation &animation) {
    if (!animationsEnabled() || animation.duration() <= 0.f || !view.m_laidOut ||
        (view.m_enteredNow && m_context.m_isLayingOut)) {
        return;
    }
    if (std::abs(delta) < 0.001f) { return; }
    add(presentationOf(view), Channel::Opacity, Rect(delta, 0.f, 0.f, 0.f), animation);
}

void Animator::appeared(View &view, Change change, const Animation *ambient) {
    std::shared_ptr<Presentation> presentation = view.m_presentation;
    if (presentation && presentation->pending == Presentation::Pending::Exit) {
        // It was to leave in this very change and has not: it never left.
        presentation->pending = Presentation::Pending::None;
        presentation->picture.reset();
        presentation->leaving = Way::None;
        release(presentation);
        return;
    }

    const Transition *transition = view.m_transition.get();
    const bool hasOwn = transition != nullptr && transition->hasAnimation;
    Way way = Way::None;
    const Animation *animation = nullptr;
    if ((ambient != nullptr || hasOwn) && canShow(view)) {
        way = wayOf(view, change, ambient != nullptr);
        // What opens in a flow goes with its neighbours, by the animation that moves them.
        animation = hasOwn && way != Way::Flow ? &transition->animation : ambient;
        if (animation == nullptr || animation->duration() <= 0.f) { way = Way::None; }
    }
    if (presentation && presentation->leaving != Way::None && presentation->leaving != way) {
        drop(presentation); // it was leaving another way, or comes at once: it is here as it is
    }
    if (way == Way::None) { return; }

    presentation = presentationOf(view);
    Presentation &shown = *presentation;
    const bool turnsBack = shown.leaving == way; // it goes on from where its picture is
    switch (way) {
        case Way::Fade: {
            const float from = turnsBack ? shown.pictureOpacity : 0.f;
            add(presentation, Channel::Opacity, Rect(from - view.getOpacity(), 0.f, 0.f, 0.f), *animation);
            break;
        }
        case Way::Move: {
            const Point from = turnsBack ? shown.pictureShift : transition->offset;
            add(presentation, Channel::Frame, movedBy(from), *animation);
            break;
        }
        case Way::Reveal: {
            const Rect from = turnsBack ? shown.clipRest : transition->from;
            const Point shift = turnsBack ? shown.pictureShift : transition->offset;
            shown.clips = true;
            shown.clipIsFrame = false;
            shown.clipRest = transition->to;
            add(presentation, Channel::Clip, difference(from, transition->to), *animation);
            add(presentation, Channel::Frame, movedBy(shift), *animation);
            break;
        }
        case Way::Flow:
            // Where it opens from is known when the layout has placed its neighbours; a picture it
            // turns back from stays until then.
            shown.pending = Presentation::Pending::Enter;
            shown.pendingAnimation = *animation;
            presentationOf(*view.m_superview)->membersPending = true;
            m_waiting.push_back(view.m_superview->m_presentation);
            return;
        case Way::None:
            break;
    }
    shown.picture.reset();
    shown.leaving = Way::None;
    shown.pictureShift = Point();
}

void Animator::disappearing(View &view, Change change, const Animation *ambient) {
    std::shared_ptr<Presentation> presentation = view.m_presentation;
    if (presentation && presentation->pending == Presentation::Pending::Enter) {
        presentation->pending = Presentation::Pending::None; // it was to come in this very change: it does not
    }

    const Transition *transition = view.m_transition.get();
    const bool hasOwn = transition != nullptr && transition->hasAnimation;
    if ((ambient == nullptr && !hasOwn) || !view.m_laidOut || !canShow(view)) { return; }
    const Way way = wayOf(view, change, ambient != nullptr);
    const Animation *animation = hasOwn && way != Way::Flow ? &transition->animation : ambient;
    if (way == Way::None || animation == nullptr || animation->duration() <= 0.f) { return; }
    const float opacity = view.getOpacity() + (presentation ? presentation->opacity : 0.f);
    if (opacity <= 0.f) { return; } // nothing of it is seen

    std::unique_ptr<DrawList> picture = takePicture(view);
    if (!picture) { return; }

    presentation = presentationOf(view);
    Presentation &shown = *presentation;
    const Rect place = placeOf(view);
    if (shown.clips && shown.clipIsFrame) {
        // It was opening: the clip stays where the view was.
        shown.clipIsFrame = false;
        shown.clipRest = place;
    }
    shown.picture = std::move(picture);
    shown.leftFrame = place;
    shown.pictureShift = Point();
    shown.pictureOpacity = view.getOpacity();
    shown.leaving = way;
    switch (way) {
        case Way::Fade:
            shown.pictureOpacity = 0.f;
            add(presentation, Channel::Opacity, Rect(view.getOpacity(), 0.f, 0.f, 0.f), *animation);
            break;
        case Way::Move:
            shown.pictureShift = transition->offset;
            add(presentation, Channel::Frame, movedBy(Point(-transition->offset.x, -transition->offset.y)), *animation);
            break;
        case Way::Reveal: {
            const Rect open = shown.clips ? shown.clipRest : transition->from;
            shown.clips = true;
            shown.clipRest = transition->to;
            add(presentation, Channel::Clip, difference(open, transition->to), *animation);
            shown.pictureShift = transition->offset;
            add(presentation, Channel::Frame, movedBy(Point(-transition->offset.x, -transition->offset.y)), *animation);
            break;
        }
        case Way::Flow:
            shown.pending = Presentation::Pending::Exit;
            shown.pendingAnimation = *animation;
            presentationOf(*view.m_superview)->membersPending = true;
            m_waiting.push_back(view.m_superview->m_presentation);
            break;
        case Way::None:
            break;
    }
    if (change == Change::Hidden || change == Change::Collapsed) { return; } // the view keeps its picture

    // What is left of a removed view is no longer the view's: the view may come back as another.
    for (const Presentation::Orphan &orphan : shown.orphans) { cancel(*orphan.presentation); }
    shown.orphans.clear();
    shown.membersPending = false;
    shown.view = nullptr;
    view.m_presentation.reset();
    switch (change) {
        case Change::Subview: {
            View &parent = *view.m_superview;
            const std::shared_ptr<Presentation> holder = presentationOf(parent);
            size_t index = 0;
            while (index < parent.m_subviews.size() && parent.m_subviews[index].get() != &view) { ++index; }
            const bool holds = !holder->orphans.empty();
            holder->orphans.push_back({presentation, index});
            if (!holds) { m_holders.push_back(holder); }
            break;
        }
        case Change::Overlay:
            m_overlayPictures.push_back(presentation);
            break;
        case Change::Passive:
            m_passivePictures.push_back(presentation);
            break;
        case Change::Hidden:
        case Change::Collapsed:
            break;
    }
}

void Animator::placeMembers(View &parent, const std::vector<Rect> &framesBefore, const std::vector<bool> &wereLaidOut) {
    const std::shared_ptr<Presentation> holder = parent.m_presentation; // held: a member may give it up
    if (!holder || !holder->membersPending) { return; }
    holder->membersPending = false;

    // What lies along the superview, in order: the views that stay, and between them the ones that
    // came (no place in the layout before) and the ones that went (none now).
    struct Member {
        enum class Kind : uint8_t {
            Stays,
            Comes,
            Goes,
        };
        Kind kind = Kind::Stays;
        float oldStart = 0.f, oldEnd = 0.f; // along the axis, in the layout before
        float newStart = 0.f, newEnd = 0.f; // and now
        // The point the member is at in the layout it has no place in: where one that came opens
        // from (in the layout before), where one that went closes to (in the layout now).
        float point = 0.f;
        View *view = nullptr;
        std::shared_ptr<Presentation> presentation; // of a member that waits
    };
    std::vector<Member> members;

    bool vertical = true;
    const bool flows = flowsAlong(parent, vertical);
    // With no record of the layout before (it did not come: Animator::step) the neighbours are
    // taken to stay where they are.
    const bool known = !wereLaidOut.empty();
    const auto startOf = [vertical](const Rect &rect) { return vertical ? rect.origin.y : rect.origin.x; };
    const auto endOf = [vertical](const Rect &rect) {
        return vertical ? rect.origin.y + rect.size.height : rect.origin.x + rect.size.width;
    };
    const auto addOrphans = [&](size_t index, bool fromIndexOn) {
        for (const Presentation::Orphan &orphan : holder->orphans) {
            if (orphan.presentation->pending != Presentation::Pending::Exit) { continue; }
            if (fromIndexOn ? orphan.index < index : orphan.index != index) { continue; }
            Member member;
            member.kind = Member::Kind::Goes;
            member.oldStart = startOf(orphan.presentation->leftFrame);
            member.oldEnd = endOf(orphan.presentation->leftFrame);
            member.presentation = orphan.presentation;
            members.push_back(std::move(member));
        }
    };

    const std::vector<std::shared_ptr<View>> &subviews = parent.m_subviews;
    for (size_t index = 0; index < subviews.size(); ++index) {
        addOrphans(index, false);
        View &view = *subviews[index];
        const std::shared_ptr<Presentation> waiting = view.m_presentation;
        const Presentation::Pending pending = waiting ? waiting->pending : Presentation::Pending::None;
        const bool wasLaidOut = known ? index < wereLaidOut.size() && wereLaidOut[index] : view.m_laidOut;
        const Rect before = known && index < framesBefore.size() ? framesBefore[index] : view.m_frame;
        Member member;
        member.view = &view;
        if (pending == Presentation::Pending::Exit) {
            member.kind = Member::Kind::Goes;
            member.oldStart = startOf(waiting->leftFrame);
            member.oldEnd = endOf(waiting->leftFrame);
            member.presentation = waiting;
        } else if (!isInFlow(view) || (view.m_isCollapsed && !wasLaidOut)) {
            if (pending == Presentation::Pending::Enter) { drop(waiting); } // no room along the superview after all
            continue;
        } else if (view.m_isCollapsed) {
            member.kind = Member::Kind::Goes; // collapsed at once: its room is gone all the same
            member.oldStart = startOf(before);
            member.oldEnd = endOf(before);
        } else if (pending == Presentation::Pending::Enter || !wasLaidOut) {
            member.kind = Member::Kind::Comes; // one that came at once takes its room all the same
            member.newStart = startOf(view.m_frame);
            member.newEnd = endOf(view.m_frame);
            if (pending == Presentation::Pending::Enter) { member.presentation = waiting; }
        } else {
            member.oldStart = startOf(before);
            member.oldEnd = endOf(before);
            member.newStart = startOf(view.m_frame);
            member.newEnd = endOf(view.m_frame);
        }
        members.push_back(std::move(member));
    }
    addOrphans(subviews.size(), true);

    // A run of members that came or went lies between two that stay: its points are counted from
    // the one before it — or from the one after, when none is before.
    const auto stays = [](const Member &member) { return member.kind == Member::Kind::Stays; };
    for (size_t first = 0; first < members.size();) {
        if (stays(members[first])) {
            ++first;
            continue;
        }
        size_t last = first;
        while (last < members.size() && !stays(members[last])) { ++last; }
        if (first == 0 && last < members.size()) {
            float before = members[last].oldStart;
            float now = members[last].newStart;
            for (size_t index = last; index-- > first;) {
                Member &member = members[index];
                if (member.kind == Member::Kind::Goes) {
                    member.point = now - (before - member.oldEnd);
                    before = member.oldStart;
                    now = member.point;
                } else {
                    member.point = before - (now - member.newEnd);
                    now = member.newStart;
                    before = member.point;
                }
            }
        } else {
            float before = first > 0 ? members[first - 1].oldEnd : 0.f;
            float now = first > 0 ? members[first - 1].newEnd : 0.f;
            for (size_t index = first; index < last; ++index) {
                Member &member = members[index];
                if (member.kind == Member::Kind::Goes) {
                    member.point = now + (member.oldStart - before);
                    before = member.oldEnd;
                    now = member.point;
                } else {
                    member.point = before + (member.newStart - now);
                    now = member.newEnd;
                    before = member.point;
                }
            }
        }
        first = last;
    }

    const auto alongAxis = [vertical](float value) { return vertical ? Point(0.f, value) : Point(value, 0.f); };
    const auto closedAt = [vertical](Rect rect, float point) {
        if (vertical) {
            rect.origin.y = point;
            rect.size.height = 0.f;
        } else {
            rect.origin.x = point;
            rect.size.width = 0.f;
        }
        return rect;
    };
    for (Member &member : members) {
        if (!member.presentation) { continue; }
        const std::shared_ptr<Presentation> presentation = member.presentation;
        Presentation &shown = *presentation;
        const Animation animation = shown.pendingAnimation;
        shown.pending = Presentation::Pending::None;
        if (!flows) { // the superview no longer lays its subviews out in a line: there, or gone, at once
            drop(presentation);
            continue;
        }
        if (member.kind == Member::Kind::Goes) {
            // The room of the view closes to a point; what it looked like stays at the edge of
            // the room that moves less, and the other edge covers it.
            const Point shift = alongAxis(shorter(member.point - member.oldStart, member.point - member.oldEnd));
            const Rect closed = closedAt(shown.leftFrame, member.point);
            const Rect open = shown.clips ? shown.clipRest : shown.leftFrame;
            shown.clips = true;
            shown.clipIsFrame = false;
            shown.clipRest = closed;
            add(presentation, Channel::Clip, difference(open, closed), animation);
            shown.pictureShift.x += shift.x;
            shown.pictureShift.y += shift.y;
            add(presentation, Channel::Frame, movedBy(Point(-shift.x, -shift.y)), animation);
        } else {
            const Rect place = placeOf(*member.view);
            Point from;
            Rect closed;
            if (shown.picture && shown.leaving == Way::Flow) {
                // It turns back before it was gone: from where its picture is, in the clip it has.
                from = Point(
                    shown.leftFrame.origin.x + shown.pictureShift.x, shown.leftFrame.origin.y + shown.pictureShift.y
                );
                closed = shown.clipRest;
            } else {
                const Point shift = alongAxis(shorter(member.point - member.newStart, member.point - member.newEnd));
                from = Point(place.origin.x + shift.x, place.origin.y + shift.y);
                closed = closedAt(place, member.point);
            }
            shown.picture.reset();
            shown.leaving = Way::None;
            shown.pictureShift = Point();
            shown.clips = true;
            shown.clipIsFrame = true;
            add(presentation, Channel::Clip, difference(closed, place), animation);
            add(presentation,
                Channel::Frame,
                movedBy(Point(from.x - place.origin.x, from.y - place.origin.y)),
                animation);
        }
    }
    release(holder);
}

void Animator::cancel(Presentation &presentation) {
    presentation.cancelled = true; // its runs are dropped at the next step
    presentation.pending = Presentation::Pending::None;
    presentation.membersPending = false;
    presentation.picture.reset();
    presentation.clips = false;
    presentation.view = nullptr;
    for (const Presentation::Orphan &orphan : presentation.orphans) { cancel(*orphan.presentation); }
    presentation.orphans.clear();
    m_moved = true;
    m_context.setNeedsRedraw();
}

void Animator::drop(const std::shared_ptr<Presentation> &presentation) {
    View *view = presentation->view;
    cancel(*presentation);
    if (view != nullptr && view->m_presentation == presentation) { view->m_presentation.reset(); }
}

void Animator::subviewRemoved(Presentation &holder, size_t index) {
    for (Presentation::Orphan &orphan : holder.orphans) {
        if (orphan.index > index) { orphan.index -= 1; }
    }
}

void Animator::subviewInserted(Presentation &holder, size_t index) {
    // What left the place the view takes stays under it.
    for (Presentation::Orphan &orphan : holder.orphans) {
        if (orphan.index > index) { orphan.index += 1; }
    }
}

void Animator::subviewsRemoved(Presentation &holder) {
    for (Presentation::Orphan &orphan : holder.orphans) { orphan.index = 0; }
}

void Animator::settle(const std::shared_ptr<Presentation> &presentation) {
    Presentation &shown = *presentation;
    if (shown.cancelled || shown.running > 0 || shown.pending != Presentation::Pending::None) { return; }
    shown.clips = false;
    shown.clipIsFrame = false;
    shown.picture.reset();
    shown.leaving = Way::None;
    shown.pictureShift = Point();
    m_moved = true;
    release(presentation);
}

void Animator::release(const std::shared_ptr<Presentation> &presentation) {
    const Presentation &shown = *presentation;
    if (shown.view == nullptr || shown.running > 0 || shown.pending != Presentation::Pending::None ||
        shown.membersPending || !shown.orphans.empty() || shown.picture || shown.clips) {
        return;
    }
    View *view = shown.view;
    if (view->m_presentation.get() == &shown) { view->m_presentation.reset(); }
}

void Animator::pruneHolders() {
    const auto over = [](const std::shared_ptr<Presentation> &picture) { return picture->isOver(); };
    for (size_t index = 0; index < m_holders.size();) {
        const std::shared_ptr<Presentation> holder = m_holders[index].lock();
        if (holder && !holder->cancelled) {
            std::erase_if(holder->orphans, [](const Presentation::Orphan &orphan) {
                return orphan.presentation->isOver();
            });
            if (!holder->orphans.empty()) {
                ++index;
                continue;
            }
            release(holder);
        }
        m_holders.erase(m_holders.begin() + static_cast<std::ptrdiff_t>(index));
    }
    std::erase_if(m_overlayPictures, over);
    std::erase_if(m_passivePictures, over);
}

std::unique_ptr<DrawList> Animator::takePicture(View &view) {
    if (!m_pictureRenderer) { m_pictureRenderer = std::make_unique<UIRenderer>(); }
    UIRenderer &renderer = *m_pictureRenderer;

    // The view draws itself as it does into the frame of the window, into a list of its own: as
    // it is, where it is in its superview — what moves it and clips it is applied when the
    // picture is drawn.
    Context *previous = Context::s_current;
    Context::s_current = &m_context;
    UIRenderer *target = m_context.m_pictureTarget;
    m_context.m_pictureTarget = &renderer;
    m_takingPicture = true;
    renderer.begin();
    view.renderBody(placeOf(view));
    renderer.end();
    m_takingPicture = false;
    m_context.m_pictureTarget = target;
    Context::s_current = previous;

    const DrawList &drawn = renderer.getDrawList();
    if (drawn.commands.empty()) { return nullptr; }
    auto picture = std::make_unique<DrawList>();
    picture->vertices = drawn.vertices;
    picture->indices = drawn.indices;
    picture->commands = drawn.commands;
    return picture;
}

void Animator::drawPicture(UIRenderer &renderer, const Presentation &presentation, Point parentOrigin) {
    if (!presentation.picture) { return; }
    const float opacity = std::clamp(presentation.pictureOpacity + presentation.opacity, 0.f, 1.f);
    if (opacity <= 0.f) { return; }
    if (opacity < 1.f) { renderer.pushOpacity(opacity); }
    if (presentation.clips) {
        renderer.pushClipRect(Rect(
            parentOrigin.x + presentation.clipRest.origin.x + presentation.clip.origin.x,
            parentOrigin.y + presentation.clipRest.origin.y + presentation.clip.origin.y,
            std::max(0.f, presentation.clipRest.size.width + presentation.clip.size.width),
            std::max(0.f, presentation.clipRest.size.height + presentation.clip.size.height)
        ));
    }
    renderer.drawList(
        *presentation.picture,
        Point(
            parentOrigin.x + presentation.pictureShift.x + presentation.frame.origin.x + presentation.offset.x,
            parentOrigin.y + presentation.pictureShift.y + presentation.frame.origin.y + presentation.offset.y
        )
    );
    if (presentation.clips) { renderer.popClipRect(); }
    if (opacity < 1.f) { renderer.popOpacity(); }
}

void Animator::drawLayerPictures(UIRenderer &renderer, Change layer) const {
    const std::vector<std::shared_ptr<Presentation>> &pictures =
        layer == Change::Passive ? m_passivePictures : m_overlayPictures;
    for (const std::shared_ptr<Presentation> &picture : pictures) { drawPicture(renderer, *picture, Point()); }
}

bool Animator::step(double now) {
    bool moved = m_moved;
    m_moved = false;

    // Members that waited for a layout that did not come open and close by themselves.
    if (!m_waiting.empty()) {
        std::vector<std::weak_ptr<Presentation>> waiting;
        waiting.swap(m_waiting);
        for (const std::weak_ptr<Presentation> &entry : waiting) {
            const std::shared_ptr<Presentation> holder = entry.lock();
            if (!holder || holder->cancelled || !holder->membersPending || holder->view == nullptr) { continue; }
            placeMembers(*holder->view, {}, {});
            moved = true;
        }
    }

    if (!m_runs.empty()) {
        moved = true;
        for (const Run &run : m_runs) {
            Presentation &shown = *run.target;
            shown.frame = Rect();
            shown.offset = Point();
            shown.opacity = 0.f;
            shown.clip = Rect();
        }
        const double speed = animationSpeed();
        bool finished = false;
        for (Run &run : m_runs) {
            Presentation &shown = *run.target;
            if (shown.cancelled) {
                run.done = true;
                finished = true;
                continue;
            }
            if (run.start < 0.0) { run.start = now; } // the first frame shows where it starts from
            const float elapsed = static_cast<float>((now - run.start) * speed);
            if (elapsed >= run.animation.duration()) {
                run.done = true;
                shown.running -= 1;
                finished = true;
                continue;
            }
            apply(shown, run.channel, run.delta, 1.f - run.animation.progress(elapsed));
        }
        if (finished) {
            std::vector<std::shared_ptr<Presentation>> settled;
            for (const Run &run : m_runs) {
                if (!run.done || run.target->cancelled || run.target->running > 0) { continue; }
                if (settled.empty() || settled.back() != run.target) { settled.push_back(run.target); }
            }
            std::erase_if(m_runs, [](const Run &run) { return run.done; });
            for (const std::shared_ptr<Presentation> &presentation : settled) { settle(presentation); }
        }
    }

    if (!m_holders.empty() || !m_overlayPictures.empty() || !m_passivePictures.empty()) { pruneHolders(); }
    return moved;
}

} // namespace PandaUI
