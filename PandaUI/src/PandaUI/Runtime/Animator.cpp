#include "PandaUI/Runtime/Animator.hpp"

#include "PandaUI/Core/Animated.hpp"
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

    Rect difference(const Rect &a, const Rect &b) {
        return Rect(
            a.origin.x - b.origin.x, a.origin.y - b.origin.y, a.size.width - b.size.width, a.size.height - b.size.height
        );
    }

    Rect movedBy(Point by) {
        return Rect(by.x, by.y, 0.f, 0.f);
    }

    Rect sum(const Rect &a, const Rect &b) {
        return Rect(
            a.origin.x + b.origin.x, a.origin.y + b.origin.y, a.size.width + b.size.width, a.size.height + b.size.height
        );
    }

    // A difference smaller than this is no motion: a hundredth of a point or of a degree, a
    // thousandth of an opacity or of a color, less of a scale and of a value of one's own.
    float stillnessOf(Animator::Channel channel) {
        switch (channel) {
            case Animator::Channel::Frame:
            case Animator::Channel::Offset:
            case Animator::Channel::Bounds:
            case Animator::Channel::Clip:
            case Animator::Channel::Rotation:
                return 0.01f;
            case Animator::Channel::Opacity:
            case Animator::Channel::Background:
            case Animator::Channel::Border:
                return 0.001f;
            case Animator::Channel::Scale:
                return 0.0001f;
            case Animator::Channel::Value:
                return 1.e-6f;
        }
        return 0.01f;
    }

    bool isStill(Animator::Channel channel, const Rect &delta) {
        const float still = stillnessOf(channel);
        return std::abs(delta.origin.x) < still && std::abs(delta.origin.y) < still &&
               std::abs(delta.size.width) < still && std::abs(delta.size.height) < still;
    }

    // Of two ways an edge may go, the shorter.
    float shorter(float a, float b) {
        return std::abs(a) <= std::abs(b) ? a : b;
    }

    void addShare(Rect &total, const Rect &delta, float share) {
        total.origin.x += delta.origin.x * share;
        total.origin.y += delta.origin.y * share;
        total.size.width += delta.size.width * share;
        total.size.height += delta.size.height * share;
    }

    void addShare(float *total, const Rect &delta, float share) {
        total[0] += delta.origin.x * share;
        total[1] += delta.origin.y * share;
        total[2] += delta.size.width * share;
        total[3] += delta.size.height * share;
    }

    // Never destroyed: a view that outlives the statics of the library may still let go of a
    // transaction.
    std::vector<TransactionRef> &transactions() {
        static auto *list = new std::vector<TransactionRef>();
        return *list;
    }

    std::vector<std::function<void()>> &completions() {
        static auto *list = new std::vector<std::function<void()>>();
        return *list;
    }

    const TransactionRef &noTransaction() {
        static const auto *none = new TransactionRef();
        return *none;
    }

    int s_teardowns = 0; // windows being destroyed (Animator::Teardown)

    TransactionRef makeTransaction(const Animation &animation, bool disabled, std::function<void()> completion) {
        TransactionRef transaction = std::make_shared<TransactionState>();
        transaction->animation = animation;
        transaction->disabled = disabled || !animationsEnabled() || animation.duration() <= 0.f;
        transaction->completion = std::move(completion);
        return transaction;
    }

} // namespace

/* ------------------------------ Transactions ------------------------------ */

TransactionState::~TransactionState() {
    // Nobody waits for it anymore. Called later, at the end of an update: this may be the
    // destructor of a view. Not when the last to wait for it went with its window.
    if (completion && s_teardowns == 0) { completions().push_back(std::move(completion)); }
}

Animator::Teardown::Teardown() {
    ++s_teardowns;
}

Animator::Teardown::~Teardown() {
    --s_teardowns;
}

void animate(const Animation &animation, const std::function<void()> &changes, std::function<void()> completion) {
    Animator::run(makeTransaction(animation, false, std::move(completion)), changes);
}

void withoutAnimation(const std::function<void()> &changes) {
    Animator::run(makeTransaction(Animation(), true, {}), changes);
}

Transaction Transaction::current() {
    Transaction transaction;
    transaction.m_state = Animator::current();
    return transaction;
}

bool Transaction::isAnimated() const {
    return m_state != nullptr && !m_state->disabled && animationsEnabled();
}

void Transaction::perform(const std::function<void()> &changes) const {
    if (m_state) {
        Animator::run(m_state, changes);
    } else if (changes) {
        changes();
    }
}

const TransactionRef &Animator::current() {
    const std::vector<TransactionRef> &stack = transactions();
    return stack.empty() ? noTransaction() : stack.back();
}

const TransactionRef &Animator::currentAnimated() {
    const TransactionRef &transaction = current();
    return transaction && !transaction->disabled && animationsEnabled() ? transaction : noTransaction();
}

void Animator::run(const TransactionRef &transaction, const std::function<void()> &changes) {
    if (!changes) { return; }
    // While the frames of a window are being made or drawn the changes are just made.
    for (const Context *context : Context::s_contexts) {
        if (context->m_isLayingOut || context->m_isRendering) {
            changes();
            return;
        }
    }
    const auto layOut = [] {
        const std::vector<Context *> contexts = Context::s_contexts; // a layout may open or close a window
        for (Context *context : contexts) {
            if (std::find(Context::s_contexts.begin(), Context::s_contexts.end(), context) !=
                Context::s_contexts.end()) {
                context->layoutIfNeeded();
            }
        }
    };
    const bool animated = !transaction->disabled;
    // What was changed before is no part of it: it is laid out by what was in force then.
    if (animated) { layOut(); }
    struct Scope {
        ~Scope() {
            transactions().pop_back();
        }
    };
    transactions().push_back(transaction);
    const Scope scope;
    changes();
    // The frames the changes lead to, made now: the views go there from where they are drawn.
    if (animated) { layOut(); }
}

void Animator::callCompletions() {
    std::vector<std::function<void()>> &waiting = completions();
    if (waiting.empty()) { return; }
    // Taken first: a completion that starts a change with nothing to wait for hands over its
    // own, which is called in the next update — a chain of them goes on a step at a time.
    std::vector<std::function<void()>> ready;
    ready.swap(waiting);
    for (const std::function<void()> &completion : ready) { completion(); }
}

bool Animator::hasCompletions() {
    return !completions().empty();
}

/* ------------------------------ Values ------------------------------ */

AnimatedValue::AnimatedValue(View &owner)
    : m_owner(owner) {}

AnimatedValue::~AnimatedValue() {
    if (m_state) { m_state->owner = nullptr; } // what still moved it is dropped at the next step
}

void AnimatedValue::changed(const float *before, const float *after, int count) {
    float delta[4] = {};
    bool differs = false;
    for (int index = 0; index < count && index < 4; ++index) {
        delta[index] = before[index] - after[index];
        differs = differs || delta[index] != 0.f;
    }
    if (!differs) { return; }
    m_owner.setNeedsDisplay();
    Animator::valueChanged(m_owner, m_state, delta, count);
}

const float *AnimatedValue::owed() const {
    return m_state && m_state->running > 0 ? m_state->owed : nullptr;
}

/* ------------------------------ Animator ------------------------------ */

Animator::Animator(Context &context)
    : m_context(context) {}

Animator::~Animator() {
    // The window is gone, and its runs with it.
    const Teardown teardown;
    for (const Run &run : m_runs) {
        if (run.value) { run.value->running = 0; }
    }
    m_runs.clear();
}

void Animator::apply(Presentation &presentation, Channel channel, const Rect &delta, float share) {
    switch (channel) {
        case Channel::Frame:
            addShare(presentation.frame, delta, share);
            break;
        case Channel::Offset:
            presentation.offset.x += delta.origin.x * share;
            presentation.offset.y += delta.origin.y * share;
            break;
        case Channel::Bounds:
            presentation.bounds.x += delta.origin.x * share;
            presentation.bounds.y += delta.origin.y * share;
            break;
        case Channel::Opacity:
            presentation.opacity += delta.origin.x * share;
            break;
        case Channel::Clip:
            addShare(presentation.clip, delta, share);
            break;
        case Channel::Scale:
            presentation.scale.width += delta.origin.x * share;
            presentation.scale.height += delta.origin.y * share;
            break;
        case Channel::Rotation:
            presentation.rotation += delta.origin.x * share;
            break;
        case Channel::Background:
            addShare(presentation.background, delta, share);
            break;
        case Channel::Border:
            addShare(presentation.border, delta, share);
            break;
        case Channel::Value:
            break;
    }
}

Rect Animator::placeOf(const View &view) {
    return Rect(
        view.m_frame.origin.x + view.m_offset.x,
        view.m_frame.origin.y + view.m_offset.y,
        view.m_frame.size.width,
        view.m_frame.size.height
    );
}

bool Animator::isInFlow(const View &view) {
    return YGNodeStyleGetPositionType(view.m_internal->ref) != YGPositionTypeAbsolute;
}

bool Animator::flowsAlong(const View &parent, bool &vertical) {
    const YGNodeConstRef node = parent.m_internal->container();
    if (YGNodeStyleGetFlexWrap(node) != YGWrapNoWrap) { return false; }
    const YGFlexDirection direction = YGNodeStyleGetFlexDirection(node);
    if (direction != YGFlexDirectionColumn && direction != YGFlexDirectionRow) { return false; }
    vertical = direction == YGFlexDirectionColumn;
    return true;
}

std::shared_ptr<Presentation> Animator::presentationOf(View &view) {
    if (!view.m_presentation) {
        view.m_presentation = std::make_shared<Presentation>();
        view.m_presentation->view = &view;
    }
    return view.m_presentation;
}

void Animator::addRun(
    const std::shared_ptr<Presentation> &target,
    Channel channel,
    Rect delta,
    const Animation &animation,
    const TransactionRef &transaction
) {
    if (isStill(channel, delta)) { return; }
    Run run;
    run.target = target;
    run.channel = channel;
    run.delta = delta;
    run.animation = animation;
    run.transaction = transaction;
    m_runs.push_back(std::move(run));
    target->running += 1;
    // Shown whole from this moment: a picture taken before the next step sees it.
    apply(*target, channel, delta, 1.f);
    m_moved = true;
    m_context.setNeedsRedraw();
}

float Animator::shareLeft(const Run &run) const {
    if (run.start < 0.0) { return 1.f; } // not shown yet: all of it
    const float elapsed = static_cast<float>((m_now - run.start) * animationSpeed());
    return 1.f - run.animation.progress(elapsed);
}

Rect Animator::takeOver(const Presentation *target, const AnimatedState *value, Channel channel) {
    Rect rest;
    for (Run &run : m_runs) {
        if (run.done || run.channel != channel || !run.animation.repeats()) { continue; }
        if (value != nullptr ? run.value.get() != value : run.target.get() != target) { continue; }
        addShare(rest, run.delta, shareLeft(run));
        run.done = true; // dropped at the next step
        run.target->running -= 1;
        if (run.value) { run.value->running -= 1; }
        m_moved = true;
        m_context.setNeedsRedraw();
    }
    return rest;
}

bool Animator::canShow(const View &view) const {
    if (!animationsEnabled() || m_takingPicture || m_context.m_isRendering || m_context.m_isLayingOut) { return false; }
    for (const View *above = view.m_superview; above != nullptr; above = above->m_superview) {
        if (!above->isShown() || !above->m_laidOut) { return false; }
    }
    return true;
}

bool Animator::shows(const View &view, const TransactionRef &transaction) const {
    if (!transaction || transaction->disabled || !animationsEnabled() || m_takingPicture) { return false; }
    // A view that got its first frame in the layout being made is placed, not moved.
    if (!view.m_laidOut || view.enteredNow()) { return false; }
    // Nor is one that is not seen: it is where it goes when it is shown.
    for (const View *shown = &view; shown != nullptr; shown = shown->m_superview) {
        if (!shown->isShown()) { return false; }
    }
    return true;
}

Animator::Way Animator::wayOf(const View &view, Change change, const TransactionRef &ambient, bool coming) const {
    Way way;
    // Inside withoutAnimation() a view comes and goes at once, whatever its transition.
    if (ambient && ambient->disabled) { return way; }
    const Transition::Side *side = nullptr;
    if (view.m_transition) { side = coming ? &view.m_transition->m_coming : &view.m_transition->m_going; }
    const bool hasAmbient = ambient != nullptr && animationsEnabled();
    const bool hasOwn = side != nullptr && side->hasAnimation;
    if ((!hasAmbient && !hasOwn) || !canShow(view)) { return way; }

    if (side == nullptr || side->isAutomatic) {
        // By itself a view fades. In the flow of its superview it opens and closes — inside an
        // animate(), which moves its neighbours as well.
        const View *parent = view.m_superview;
        bool vertical = true;
        way.inFlow = hasAmbient && (change == Change::Collapsed || change == Change::Subview) && parent != nullptr &&
                     isInFlow(view) && flowsAlong(*parent, vertical);
        way.parts = way.inFlow ? 0 : Transition::FADE;
    } else {
        way.parts = side->parts;
        if (way.parts == 0) { return way; } // Transition::none()
    }
    // What opens in a flow goes with its neighbours, by the animation that moves them.
    way.animation = hasOwn && !way.inFlow ? &side->animation : &ambient->animation;
    if (way.animation->duration() <= 0.f) { return way; }
    if (hasAmbient) { way.transaction = ambient; }
    way.atOnce = false;
    return way;
}

void Animator::frameChanged(View &view, Rect before, Rect after, const TransactionRef &transaction) {
    Rect delta = difference(before, after);
    Presentation *shown = view.m_presentation.get();
    if (shown != nullptr) {
        // What is drawn in the place of the view goes where the view went.
        if (shown->picture) {
            shown->pictureMoved.x -= delta.origin.x;
            shown->pictureMoved.y -= delta.origin.y;
        }
        if (shown->clips && !shown->clipIsFrame) {
            shown->clipRest.origin.x -= delta.origin.x;
            shown->clipRest.origin.y -= delta.origin.y;
        }
        if (shown->running > 0) { delta = sum(delta, takeOver(shown, nullptr, Channel::Frame)); }
    }
    if (!transaction || transaction->disabled || !animationsEnabled() || isStill(Channel::Frame, delta)) { return; }
    if (view.m_isHidden && !(shown != nullptr && shown->picture)) { return; } // nothing of it is drawn
    const std::shared_ptr<Presentation> presentation = presentationOf(view);
    const Animation &animation = transaction->animation;
    addRun(presentation, Channel::Frame, delta, animation, transaction);
    if (presentation->clips) {
        addRun(
            presentation,
            Channel::Clip,
            presentation->clipIsFrame ? delta : movedBy(delta.origin),
            animation,
            transaction
        );
    }
}

void Animator::changed(View &view, Channel channel, Rect delta) {
    // A property that repeats is taken over: what is set now goes on from where that is drawn.
    const Presentation *shown = view.m_presentation.get();
    if (shown != nullptr && shown->running > 0) { delta = sum(delta, takeOver(shown, nullptr, channel)); }
    const TransactionRef &transaction = currentAnimated();
    if (!shows(view, transaction) || isStill(channel, delta)) { return; }
    addRun(presentationOf(view), channel, delta, transaction->animation, transaction);
}

void Animator::valueChanged(View &owner, std::shared_ptr<AnimatedState> &state, const float *delta, int count) {
    Context *context = owner.m_context;
    if (context == nullptr) { return; } // in no window: it is where it was put
    Animator &animator = *context->m_animator;
    Rect rest(
        count > 0 ? delta[0] : 0.f, count > 1 ? delta[1] : 0.f, count > 2 ? delta[2] : 0.f, count > 3 ? delta[3] : 0.f
    );
    if (state && state->running > 0) { rest = sum(rest, animator.takeOver(nullptr, state.get(), Channel::Value)); }
    const TransactionRef &transaction = currentAnimated();
    if (!animator.shows(owner, transaction) || isStill(Channel::Value, rest)) { return; }
    if (!state) {
        state = std::make_shared<AnimatedState>();
        state->owner = &owner;
    }
    // A run of the view as any other: what takes the view out of its window, or the view away,
    // ends it.
    Run run;
    run.target = animator.presentationOf(owner);
    run.value = state;
    run.channel = Channel::Value;
    run.delta = rest;
    run.animation = transaction->animation;
    run.transaction = transaction;
    run.target->running += 1;
    animator.m_runs.push_back(std::move(run));
    state->running += 1;
    addShare(state->owed, rest, 1.f); // drawn from where it was until the next step
    animator.m_moved = true;
    context->setNeedsRedraw();
}

void Animator::appeared(View &view, Change change, const TransactionRef &ambient) {
    std::shared_ptr<Presentation> presentation = view.m_presentation;
    if (presentation && presentation->pending == Presentation::Pending::Exit) {
        // It was to leave in this very change and has not: it never left.
        presentation->pending = Presentation::Pending::None;
        presentation->pendingTransaction.reset();
        presentation->picture.reset();
        release(presentation);
        return;
    }

    const Way way = wayOf(view, change, ambient, true);
    if (way.atOnce) {
        // It is here as it is: what was left of it on its way out is dropped.
        if (presentation && presentation->picture) { drop(presentation); }
        return;
    }

    presentation = presentationOf(view);
    Presentation &shown = *presentation;
    if (way.inFlow) {
        // Where it opens from is known when the layout has placed its neighbours; a picture it
        // turns back from stays until then.
        shown.pending = Presentation::Pending::Enter;
        shown.pendingTransaction = way.transaction;
        presentationOf(*view.m_superview)->membersPending = true;
        m_waiting.push_back(view.m_superview->m_presentation);
        return;
    }

    const Transition::Side *side = view.m_transition ? &view.m_transition->m_coming : nullptr;
    const Animation &animation = *way.animation;
    const Size scale = view.getScale();
    if (shown.picture) {
        // It turns back before it was gone: it goes on from where its picture is.
        comeFromPicture(view, presentation, animation, way.transaction);
        addRun(presentation, Channel::Frame, movedBy(shown.pictureShift), animation, way.transaction);
        if (way.parts & Transition::REVEAL) {
            const Rect from = shown.clips ? shown.clipRest : side->from;
            shown.clips = true;
            shown.clipIsFrame = false;
            shown.clipRest = side->to;
            addRun(presentation, Channel::Clip, difference(from, side->to), animation, way.transaction);
        } else if (shown.clips) {
            // It was being covered: it is uncovered again, up to its frame.
            const Rect covered = shown.clipRest;
            shown.clipIsFrame = true;
            addRun(presentation, Channel::Clip, difference(covered, placeOf(view)), animation, way.transaction);
        }
    } else {
        // It comes from what its transition says it is while away.
        if (way.parts & Transition::FADE) {
            addRun(presentation, Channel::Opacity, Rect(-view.getAlpha(), 0.f, 0.f, 0.f), animation, way.transaction);
        }
        if (way.parts & Transition::MOVE) {
            addRun(presentation, Channel::Frame, movedBy(side->offset), animation, way.transaction);
        }
        if (way.parts & Transition::SCALE) {
            const Rect grows(scale.width * (side->scale - 1.f), scale.height * (side->scale - 1.f), 0.f, 0.f);
            addRun(presentation, Channel::Scale, grows, animation, way.transaction);
        }
        if (way.parts & Transition::REVEAL) {
            shown.clips = true;
            shown.clipIsFrame = false;
            shown.clipRest = side->to;
            addRun(presentation, Channel::Clip, difference(side->from, side->to), animation, way.transaction);
        }
    }
    shown.picture.reset();
    shown.pictureShift = Point();
    shown.pictureMoved = Point();
    if (shown.running == 0) { settle(presentation); } // nothing of it differs from the view: it is just here
}

void Animator::comeFromPicture(
    View &view,
    const std::shared_ptr<Presentation> &presentation,
    const Animation &animation,
    const TransactionRef &transaction
) {
    const Presentation &shown = *presentation;
    const Size scale = view.getScale();
    addRun(
        presentation,
        Channel::Opacity,
        Rect(shown.pictureOpacity - view.getAlpha(), 0.f, 0.f, 0.f),
        animation,
        transaction
    );
    addRun(
        presentation,
        Channel::Scale,
        Rect(shown.pictureScale.width - scale.width, shown.pictureScale.height - scale.height, 0.f, 0.f),
        animation,
        transaction
    );
    addRun(
        presentation,
        Channel::Rotation,
        Rect(shown.pictureRotation - view.getRotation(), 0.f, 0.f, 0.f),
        animation,
        transaction
    );
}

void Animator::disappearing(View &view, Change change, const TransactionRef &ambient) {
    std::shared_ptr<Presentation> presentation = view.m_presentation;
    if (presentation && presentation->pending == Presentation::Pending::Enter) {
        presentation->pending = Presentation::Pending::None; // it was to come in this very change: it does not
        presentation->pendingTransaction.reset();
        release(presentation); // with nothing else on its way the view is at rest again
        presentation = view.m_presentation;
    }
    if (!view.m_laidOut) { return; }
    const Way way = wayOf(view, change, ambient, false);
    if (way.atOnce) { return; }
    const float opacity = view.getAlpha() + (presentation ? presentation->opacity : 0.f);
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
    const Size scale = view.getScale();
    shown.picture = std::move(picture);
    shown.leftFrame = place;
    shown.pictureShift = Point();
    shown.pictureMoved = Point();
    shown.pictureOpacity = view.getAlpha();
    shown.pictureScale = scale;
    shown.pictureRotation = view.getRotation();
    shown.pictureAnchor = view.getTransformAnchor();
    if (way.inFlow) {
        shown.pending = Presentation::Pending::Exit;
        shown.pendingTransaction = way.transaction;
        presentationOf(*view.m_superview)->membersPending = true;
        m_waiting.push_back(view.m_superview->m_presentation);
    } else {
        // It goes to what its transition says it is while away, and its picture ends up there.
        const Transition::Side *side = view.m_transition ? &view.m_transition->m_going : nullptr;
        const Animation &animation = *way.animation;
        if (way.parts & Transition::FADE) {
            shown.pictureOpacity = 0.f;
            addRun(presentation, Channel::Opacity, Rect(view.getAlpha(), 0.f, 0.f, 0.f), animation, way.transaction);
        }
        if (way.parts & Transition::MOVE) {
            shown.pictureShift = side->offset;
            addRun(
                presentation,
                Channel::Frame,
                movedBy(Point(-side->offset.x, -side->offset.y)),
                animation,
                way.transaction
            );
        }
        if (way.parts & Transition::SCALE) {
            shown.pictureScale = Size(scale.width * side->scale, scale.height * side->scale);
            const Rect shrinks(scale.width * (1.f - side->scale), scale.height * (1.f - side->scale), 0.f, 0.f);
            addRun(presentation, Channel::Scale, shrinks, animation, way.transaction);
        }
        if (way.parts & Transition::REVEAL) {
            const Rect open = shown.clips ? shown.clipRest : side->from;
            shown.clips = true;
            shown.clipRest = side->to;
            addRun(presentation, Channel::Clip, difference(open, side->to), animation, way.transaction);
        }
        if (shown.running == 0) {
            // Nothing of its transition is to be seen: it is gone at once.
            shown.picture.reset();
            settle(presentation);
            return;
        }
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
        const TransactionRef transaction = std::move(shown.pendingTransaction);
        shown.pendingTransaction.reset();
        shown.pending = Presentation::Pending::None;
        // The superview no longer lays its subviews out in a line, or what was to show them is
        // gone: there, or gone, at once.
        if (!flows || !transaction) {
            drop(presentation);
            continue;
        }
        const Animation &animation = transaction->animation;
        if (member.kind == Member::Kind::Goes) {
            // The room of the view closes to a point; what it looked like stays at the edge of
            // the room that moves less, and the other edge covers it.
            const Point shift = alongAxis(shorter(member.point - member.oldStart, member.point - member.oldEnd));
            const Rect closed = closedAt(shown.leftFrame, member.point);
            const Rect open = shown.clips ? shown.clipRest : shown.leftFrame;
            shown.clips = true;
            shown.clipIsFrame = false;
            shown.clipRest = closed;
            addRun(presentation, Channel::Clip, difference(open, closed), animation, transaction);
            shown.pictureShift.x += shift.x;
            shown.pictureShift.y += shift.y;
            addRun(presentation, Channel::Frame, movedBy(Point(-shift.x, -shift.y)), animation, transaction);
            if (shown.running == 0) { settle(presentation); } // it had no room to close: it is gone
        } else {
            const Rect place = placeOf(*member.view);
            Point from;
            Rect closed;
            if (shown.picture) {
                // It turns back before it was gone: from where its picture is, in the clip it has.
                from = Point(
                    shown.leftFrame.origin.x + shown.pictureMoved.x + shown.pictureShift.x,
                    shown.leftFrame.origin.y + shown.pictureMoved.y + shown.pictureShift.y
                );
                closed = shown.clips ? shown.clipRest : Rect(from, place.size);
                comeFromPicture(*member.view, presentation, animation, transaction);
            } else {
                const Point shift = alongAxis(shorter(member.point - member.newStart, member.point - member.newEnd));
                from = Point(place.origin.x + shift.x, place.origin.y + shift.y);
                closed = closedAt(place, member.point);
            }
            shown.picture.reset();
            shown.pictureShift = Point();
            shown.pictureMoved = Point();
            shown.clips = true;
            shown.clipIsFrame = true;
            addRun(presentation, Channel::Clip, difference(closed, place), animation, transaction);
            addRun(
                presentation,
                Channel::Frame,
                movedBy(Point(from.x - place.origin.x, from.y - place.origin.y)),
                animation,
                transaction
            );
            if (shown.running == 0) { settle(presentation); }
        }
    }
    release(holder);
}

void Animator::cancel(Presentation &presentation) {
    presentation.cancelled = true; // its runs are dropped at the next step
    presentation.pending = Presentation::Pending::None;
    presentation.pendingTransaction.reset();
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
    shown.pictureShift = Point();
    shown.pictureMoved = Point();
    m_moved = true;
    m_context.setNeedsRedraw();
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
    // it is, where it is in its superview — what moves it, turns it and clips it is applied when
    // the picture is drawn.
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
    const Size scale(
        presentation.pictureScale.width + presentation.scale.width,
        presentation.pictureScale.height + presentation.scale.height
    );
    const float rotation = presentation.pictureRotation + presentation.rotation;
    if (scale.width == 0.f || scale.height == 0.f) { return; } // flattened to nothing
    if (opacity < 1.f) { renderer.pushOpacity(opacity); }
    if (presentation.clips) {
        renderer.pushClipRect(Rect(
            parentOrigin.x + presentation.clipRest.origin.x + presentation.clip.origin.x,
            parentOrigin.y + presentation.clipRest.origin.y + presentation.clip.origin.y,
            std::max(0.f, presentation.clipRest.size.width + presentation.clip.size.width),
            std::max(0.f, presentation.clipRest.size.height + presentation.clip.size.height)
        ));
    }
    const Point shift(
        parentOrigin.x + presentation.pictureMoved.x + presentation.pictureShift.x + presentation.frame.origin.x +
            presentation.offset.x,
        parentOrigin.y + presentation.pictureMoved.y + presentation.pictureShift.y + presentation.frame.origin.y +
            presentation.offset.y
    );
    const bool transformed = scale.width != 1.f || scale.height != 1.f || rotation != 0.f;
    if (transformed) {
        const Rect &left = presentation.leftFrame;
        const Point anchor(
            shift.x + left.origin.x + presentation.pictureAnchor.x * left.size.width,
            shift.y + left.origin.y + presentation.pictureAnchor.y * left.size.height
        );
        renderer.pushTransform(AffineTransform::make(scale, rotation, anchor));
    }
    renderer.drawList(*presentation.picture, shift);
    if (transformed) { renderer.popTransform(); }
    if (presentation.clips) { renderer.popClipRect(); }
    if (opacity < 1.f) { renderer.popOpacity(); }
}

void Animator::drawLayerPictures(UIRenderer &renderer, Change layer) const {
    const std::vector<std::shared_ptr<Presentation>> &pictures =
        layer == Change::Passive ? m_passivePictures : m_overlayPictures;
    for (const std::shared_ptr<Presentation> &picture : pictures) { drawPicture(renderer, *picture, Point()); }
}

bool Animator::step(double now) {
    m_now = now;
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
            if (run.value) { std::fill(std::begin(run.value->owed), std::end(run.value->owed), 0.f); }
            Presentation &shown = *run.target;
            shown.frame = Rect();
            shown.offset = Point();
            shown.bounds = Point();
            shown.opacity = 0.f;
            shown.clip = Rect();
            shown.scale = Size();
            shown.rotation = 0.f;
            std::fill(std::begin(shown.background), std::end(shown.background), 0.f);
            std::fill(std::begin(shown.border), std::end(shown.border), 0.f);
        }
        const double speed = animationSpeed();
        bool finished = false;
        for (Run &run : m_runs) {
            if (run.done) { // taken over by a change made since the last step
                finished = true;
                continue;
            }
            if (run.start < 0.0) { run.start = now; } // the first frame shows where it starts from
            const float elapsed = static_cast<float>((now - run.start) * speed);
            // What it moved is gone, or has left this window: it is dropped.
            const bool gone = run.target->cancelled || (run.value && run.value->owner == nullptr);
            if (gone || elapsed >= run.animation.duration()) {
                run.done = true;
                run.target->running -= 1;
                if (run.value) { run.value->running -= 1; }
                finished = true;
                continue;
            }
            const float share = 1.f - run.animation.progress(elapsed);
            if (run.value) {
                addShare(run.value->owed, run.delta, share);
            } else {
                apply(*run.target, run.channel, run.delta, share);
            }
        }
        if (finished) {
            std::vector<std::shared_ptr<Presentation>> settled;
            for (const Run &run : m_runs) {
                if (!run.done || run.target->cancelled || run.target->running > 0) { continue; }
                if (settled.empty() || settled.back() != run.target) { settled.push_back(run.target); }
            }
            // The transactions the runs were of are let go of here: one that nothing else holds
            // hands its completion over.
            std::erase_if(m_runs, [](const Run &run) { return run.done; });
            for (const std::shared_ptr<Presentation> &presentation : settled) { settle(presentation); }
        }
    }

    if (!m_holders.empty() || !m_overlayPictures.empty() || !m_passivePictures.empty()) { pruneHolders(); }
    return moved;
}

} // namespace PandaUI
