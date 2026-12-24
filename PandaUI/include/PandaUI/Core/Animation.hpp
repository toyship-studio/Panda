#pragma once

#include "PandaUI/Core/Base.hpp"

#include <algorithm>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>

namespace PandaUI {

class Animator;
class View;
struct TransactionState;

// How a change gets from what is on the screen to what the view has become: how long it takes and
// how it moves on the way. A description, not a running thing (the Animation of SwiftUI, the
// timing of a CAAnimation): the changes made inside animate() are shown by it.
//
// A change is made at once — the view is where it goes, takes input there and is laid out there
// from that moment. Only what is drawn follows by the animation: the frames the layout gave, the
// offset, the scale, the rotation and the opacity of a view, the colors of its layer, a value
// of its own (Animated), and the views that came or went (Transition).
class Animation {
public:
    constexpr Animation() = default;

    static constexpr Animation linear(float duration) {
        return curve(duration, 0.f, 0.f, 1.f, 1.f);
    }
    static constexpr Animation easeIn(float duration) {
        return curve(duration, 0.42f, 0.f, 1.f, 1.f);
    }
    static constexpr Animation easeOut(float duration) {
        return curve(duration, 0.f, 0.f, 0.58f, 1.f);
    }
    static constexpr Animation easeInOut(float duration) {
        return curve(duration, 0.42f, 0.f, 0.58f, 1.f);
    }
    // The timing curve of CSS and of CAMediaTimingFunction: a cubic Bézier from (0, 0) to (1, 1)
    // with these two control points.
    static constexpr Animation curve(float duration, float x1, float y1, float x2, float y2) {
        Animation animation;
        animation.m_kind = Kind::Curve;
        animation.m_length = std::max(0.f, duration);
        animation.m_a = std::clamp(x1, 0.f, 1.f);
        animation.m_b = y1;
        animation.m_c = std::clamp(x2, 0.f, 1.f);
        animation.m_d = y2;
        return animation;
    }
    // A spring. `response` — about how long it takes to arrive, in seconds; `bounce` — how far it
    // swings past: 0 arrives without passing, 0.3 passes a little and comes back.
    static constexpr Animation spring(float response, float bounce = 0.f) {
        Animation animation;
        animation.m_kind = Kind::Spring;
        if (response <= 0.f) { return animation; } // no time to take: at once
        const float frequency = 6.28318530717958647692f / response;
        const float damping = std::clamp(1.f - bounce, 0.05f, 1.f);
        animation.m_a = frequency;
        animation.m_b = damping;
        // The time after which what is left of the swing stays under a thousandth of the way: of
        // the envelope e^(-damping * frequency * t), and of (1 + frequency * t) * e^(-frequency * t)
        // for a spring with no bounce.
        animation.m_length = damping >= 1.f ? 9.233f / frequency : 6.908f / (damping * frequency);
        return animation;
    }
    // The same animation, started `delay` seconds later.
    constexpr Animation delayed(float delay) const {
        Animation animation = *this;
        animation.m_delay = std::max(0.f, delay);
        return animation;
    }
    // The same animation run `count` times over, each time from where the change started; with
    // `autoreverses` every second run goes back the way it came (a count of 3: there, back,
    // there). It ends where the change put the view, so an even count that goes back ends with a
    // jump.
    constexpr Animation repeated(int count, bool autoreverses = false) const {
        Animation animation = *this;
        animation.m_repeats = static_cast<float>(std::max(1, count));
        animation.m_autoreverses = autoreverses;
        return animation;
    }
    // Run over and over until the same property is changed again: what is drawn goes on from
    // where it is then (a mark that pulses, a wheel that turns).
    constexpr Animation repeatedForever(bool autoreverses = false) const {
        Animation animation = *this;
        animation.m_repeats = std::numeric_limits<float>::infinity();
        animation.m_autoreverses = autoreverses;
        return animation;
    }

    // The share of the way done `elapsed` seconds after the change: 0 at its moment, 1 from
    // duration() on (a spring that bounces passes 1 on the way; one that repeats starts over).
    float progress(float elapsed) const;
    // The seconds after which the change is where it goes; infinite for one repeated forever.
    constexpr float duration() const {
        return m_length > 0.f ? m_delay + m_length * m_repeats : m_delay;
    }
    constexpr bool repeats() const {
        return m_repeats > 1.f && m_length > 0.f;
    }

private:
    enum class Kind : uint8_t {
        Curve,
        Spring,
    };

    float once(float time) const; // the share of the way `time` seconds into one run

    Kind m_kind = Kind::Curve;
    bool m_autoreverses = false;
    float m_delay = 0.f;
    float m_length = 0.f;  // seconds one run takes, the delay aside
    float m_repeats = 1.f; // how many runs
    // Curve: the control points. Spring: m_a is the angular frequency, m_b the damping ratio.
    float m_a = 0.f;
    float m_b = 0.f;
    float m_c = 1.f;
    float m_d = 1.f;
};

// How a view comes and goes when it is added, removed, shown, hidden or collapsed
// (View::setTransition): what it differs by, while it is away, from the view in its place.
// Transitions add up — `fade().combined(scale(0.9f))` comes growing out of nothing —, and the two
// ways may differ (`asymmetric`).
class Transition {
public:
    Transition() = default;

    // A view in the flow of its superview opens and closes along it, and its neighbours move
    // with it (a section of a form, a row of a stack); a view placed by hand, hidden in its
    // place or laid over the window fades.
    static Transition automatic() {
        return {};
    }
    // At once.
    static Transition none() {
        return part(0);
    }
    static Transition fade() {
        return part(FADE);
    }
    // Comes from, and leaves to, a place `offset` away from its own.
    static Transition move(Point offset) {
        Transition transition = part(MOVE);
        transition.m_coming.offset = transition.m_going.offset = offset;
        return transition;
    }
    // Comes from, and leaves to, `scale` times its size, about the anchor of its transform
    // (View::setTransformAnchor).
    static Transition scale(float scale) {
        Transition transition = part(SCALE);
        transition.m_coming.scale = transition.m_going.scale = scale;
        return transition;
    }
    // Uncovered and covered by an edge: the view is drawn inside a clip that goes from `from` to
    // `to`, rectangles in the coordinates of its superview — the rows a list opens under one of
    // its rows, and closes with the two the other way round. `offset` moves it as move() does.
    static Transition reveal(Rect from, Rect to, Point offset = {}) {
        Transition transition = part(offset.x != 0.f || offset.y != 0.f ? REVEAL | MOVE : REVEAL);
        transition.m_coming.from = transition.m_going.from = from;
        transition.m_coming.to = transition.m_going.to = to;
        transition.m_coming.offset = transition.m_going.offset = offset;
        return transition;
    }
    // Comes as `coming` does and goes as `going` does: a notice that slides in and fades out.
    static Transition asymmetric(const Transition &coming, const Transition &going) {
        Transition transition;
        transition.m_coming = coming.m_coming;
        transition.m_going = going.m_going;
        return transition;
    }

    // Both at the same time. Offsets add up and scales multiply; what is automatic gives way to
    // the other, and none() adds nothing.
    Transition combined(const Transition &other) const {
        Transition transition = *this;
        transition.m_coming.add(other.m_coming);
        transition.m_going.add(other.m_going);
        return transition;
    }
    // The view comes and goes by this animation whenever it does, with no animate() around it —
    // a tooltip, a menu, a dialog. It serves a view that fades, moves, grows or is revealed by
    // itself: one that opens in a flow moves its neighbours, and that takes an animate().
    Transition with(const Animation &ownAnimation) const {
        Transition transition = *this;
        transition.m_coming.animation = transition.m_going.animation = ownAnimation;
        transition.m_coming.hasAnimation = transition.m_going.hasAnimation = true;
        return transition;
    }

private:
    enum : uint8_t {
        FADE = 1,
        MOVE = 2,
        SCALE = 4,
        REVEAL = 8,
    };
    // One way of the two: what the view differs by while it is away.
    struct Side {
        bool isAutomatic = true;
        bool hasAnimation = false;
        uint8_t parts = 0;
        float scale = 1.f;
        Point offset;
        Rect from;
        Rect to;
        Animation animation;

        void add(const Side &other) {
            Side sum = *this;
            if (!other.isAutomatic) {
                if (isAutomatic) {
                    sum = other;
                } else {
                    sum.parts |= other.parts;
                    sum.offset.x += other.offset.x;
                    sum.offset.y += other.offset.y;
                    sum.scale *= other.scale;
                    if (other.parts & REVEAL) {
                        sum.from = other.from;
                        sum.to = other.to;
                    }
                }
            }
            // The animation of the first of the two that has one.
            sum.hasAnimation = hasAnimation || other.hasAnimation;
            sum.animation = hasAnimation ? animation : other.animation;
            *this = sum;
        }
    };

    static Transition part(int parts) {
        Transition transition;
        transition.m_coming.isAutomatic = transition.m_going.isAutomatic = false;
        transition.m_coming.parts = transition.m_going.parts = static_cast<uint8_t>(parts);
        return transition;
    }
    bool isAutomatic() const {
        return m_coming.isAutomatic && m_going.isAutomatic && !m_coming.hasAnimation && !m_going.hasAnimation;
    }

    Side m_coming;
    Side m_going;

    friend class Animator;
    friend class View;
};

// Makes the changes and shows them by the animation (the UIView.animate of UIKit):
//
//     animate(Motion::standard, [&] { body->setCollapsed(true); });
//
// The changes are made at once, as without it: the views are where they go, are laid out and
// take input there. What is drawn follows them: a view the layout moved or resized goes from its
// old frame to the new one; the offset, the scale, the rotation and the opacity of a view, the
// colors of its layer and a value of its own (Animated) go from what they were; a view that
// was added, removed, shown, hidden or collapsed comes or goes by its transition. A change made
// while another still moves starts from what is on the screen. The views of every window are
// served alike, and an animate() inside another shows its changes by its own animation.
//
// `completion` is called once, when nothing of these changes is on its way anymore: every run
// they started is over, every view that left is drawn no more, and everyone who kept the
// Transaction has let go of it. It is called from the update of a window (Context::update) —
// never from inside a layout or a draw, and never before animate() returns: with nothing to wait
// for (the animations are off, the animation takes no time, nothing has changed) it is the next
// update. It may be the update of another window than the one that changed: a completion takes
// the context from its views. It is not called when what it still waited for went with its
// window — the window was destroyed with the views on their way, or with the task that kept the
// Transaction. What may be gone by then is to be captured by a weak pointer.
void animate(const Animation &animation, const std::function<void()> &changes, std::function<void()> completion = {});
// Makes the changes at once, whatever animate() it is called in (the performWithoutAnimation of
// UIKit): what is set inside is not shown on its way, and a view that comes or goes there does
// so with no transition, its own animation or not — a row of a list that is bound to another
// item, a screen put back as it was left. The frames of the layout are shown by the pass that
// makes them: Context::layoutIfNeeded() called inside places at once what the changes moved.
void withoutAnimation(const std::function<void()> &changes);

// The animate() being run, for a view that makes its changes later: a tree asked to open a row
// makes its rows before the next frame. Taken inside the animate(), it makes changes as a part
// of it afterwards — by its animation —, and the completion waits until every copy of this is
// let go of. So it is kept only as long as the work takes: by the task that does the work
// (Context::postDeferred runs it at the start of the next update, whatever is hidden by then),
// not by a member of a view that may never be asked again.
class Transaction {
public:
    Transaction() = default;
    // Of the animate() or the withoutAnimation() being run; none outside one.
    static Transaction current();

    // There is one: taken inside an animate() or a withoutAnimation().
    bool isValid() const {
        return m_state != nullptr;
    }
    explicit operator bool() const {
        return isValid();
    }
    // The changes made in it are shown on their way: not in withoutAnimation(), with the
    // animations off, or by an animation that takes no time.
    bool isAnimated() const;
    // Makes the changes as animate() would have; with none kept — just makes them.
    void perform(const std::function<void()> &changes) const;

private:
    std::shared_ptr<TransactionState> m_state;
};

// Whether changes animate at all. Off: every animate() makes its changes at once and nothing comes
// or goes by a transition — for a program that reads the window (a UI test), for a user who wants
// no motion. On by default; of the whole process, like the theme.
void setAnimationsEnabled(bool enabled);
bool animationsEnabled();
// How fast the time of the animations runs: 0.1 shows every transition ten times slower, to look
// at it. 1 by default.
void setAnimationSpeed(float speed);
float animationSpeed();

} // namespace PandaUI
