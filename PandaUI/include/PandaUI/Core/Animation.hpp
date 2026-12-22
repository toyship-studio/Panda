#pragma once

#include "PandaUI/Core/Base.hpp"

#include <algorithm>
#include <cstdint>

namespace PandaUI {

// How a change gets from what is on the screen to what the view has become: how long it takes and
// how it moves on the way. A description, not a running thing (the Animation of SwiftUI, the
// timing of a CAAnimation): the context runs it for the changes made inside View::animate.
//
// A change is made at once — the view is where it goes, takes input there and is laid out there
// from that moment. Only what is drawn follows by the animation: the frames the layout gave, the
// frame offset, the opacity, and the views that came or went (Transition).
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

    // The share of the way done `elapsed` seconds after the change: 0 at its moment, 1 from
    // duration() on (a spring that bounces passes 1 on the way).
    float progress(float elapsed) const;
    // The seconds after which the change is where it goes.
    constexpr float duration() const {
        return m_delay + m_length;
    }

private:
    enum class Kind : uint8_t {
        Curve,
        Spring,
    };

    Kind m_kind = Kind::Curve;
    float m_delay = 0.f;
    float m_length = 0.f; // seconds from the start to the end, the delay aside
    // Curve: the control points. Spring: m_a is the angular frequency, m_b the damping ratio.
    float m_a = 0.f;
    float m_b = 0.f;
    float m_c = 1.f;
    float m_d = 1.f;
};

// How a view comes and goes when it is added, removed, shown, hidden or collapsed inside an
// animated change (View::setTransition).
struct Transition {
    enum class Kind : uint8_t {
        // A view in the flow of its superview opens and closes along it, and its neighbours move
        // with it (a section of a form, a row of a stack); a view placed by hand, hidden in its
        // place or laid over the window fades.
        Automatic,
        None, // at once
        Fade,
        // Comes from, and leaves to, a place `offset` away from its own.
        Move,
        // Uncovered and covered by an edge: the view is drawn inside a clip that goes from `from`
        // to `to`, rectangles in the coordinates of its superview — the rows a list opens under
        // one of its rows. `offset` moves it as Move does.
        Reveal,
    };

    static Transition automatic() {
        return {};
    }
    static Transition none() {
        Transition transition;
        transition.kind = Kind::None;
        return transition;
    }
    static Transition fade() {
        Transition transition;
        transition.kind = Kind::Fade;
        return transition;
    }
    static Transition move(Point offset) {
        Transition transition;
        transition.kind = Kind::Move;
        transition.offset = offset;
        return transition;
    }
    static Transition reveal(Rect from, Rect to, Point offset = {}) {
        Transition transition;
        transition.kind = Kind::Reveal;
        transition.from = from;
        transition.to = to;
        transition.offset = offset;
        return transition;
    }
    // The view comes and goes by this animation whenever it does, with no animate() around it —
    // a tooltip, a menu, a dialog. It serves a view that fades, moves or is revealed by itself: one
    // that opens in a flow moves its neighbours, and that takes an animate().
    Transition with(const Animation &ownAnimation) const {
        Transition transition = *this;
        transition.animation = ownAnimation;
        transition.hasAnimation = true;
        return transition;
    }

    Kind kind = Kind::Automatic;
    bool hasAnimation = false;
    Point offset;
    Rect from;
    Rect to;
    Animation animation;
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
