#include "PandaUI/Core/Animation.hpp"

#include <algorithm>
#include <cmath>

namespace PandaUI {

namespace {

    bool s_animationsEnabled = true;
    float s_animationSpeed = 1.f;

    // One coordinate of a cubic Bézier from 0 to 1 with the control values p1 and p2.
    float bezierAt(float t, float p1, float p2) {
        const float u = 1.f - t;
        return 3.f * u * u * t * p1 + 3.f * u * t * t * p2 + t * t * t;
    }

    // The y of the timing curve at the share x of its time. The x of the curve grows with its
    // parameter (the control points lie between 0 and 1), so the parameter is found by halving.
    float timingCurve(float x, float x1, float y1, float x2, float y2) {
        float low = 0.f;
        float high = 1.f;
        float t = x;
        for (int step = 0; step < 24; ++step) {
            const float value = bezierAt(t, x1, x2);
            if (std::abs(value - x) < 1.e-5f) { break; }
            if (value < x) {
                low = t;
            } else {
                high = t;
            }
            t = (low + high) * 0.5f;
        }
        return bezierAt(t, y1, y2);
    }

} // namespace

float Animation::once(float time) const {
    if (time >= m_length) { return 1.f; }
    if (time <= 0.f) { return 0.f; }
    if (m_kind == Kind::Curve) { return timingCurve(time / m_length, m_a, m_b, m_c, m_d); }

    const float frequency = m_a;
    const float damping = m_b;
    if (damping >= 1.f) { return 1.f - (1.f + frequency * time) * std::exp(-frequency * time); }
    const float damped = frequency * std::sqrt(1.f - damping * damping);
    const float envelope = std::exp(-damping * frequency * time);
    return 1.f - envelope * (std::cos(damped * time) + damping * frequency / damped * std::sin(damped * time));
}

float Animation::progress(float elapsed) const {
    const float time = elapsed - m_delay;
    if (!repeats()) { return once(time); }
    if (time >= m_length * m_repeats) { return 1.f; } // it ends where the change put the view
    if (time <= 0.f) { return 0.f; }
    // Every run starts over; one that goes back is the run before it, the other way round.
    const float period = m_autoreverses ? m_length * 2.f : m_length;
    const float local = std::fmod(time, period);
    return local < m_length ? once(local) : once(period - local);
}

void setAnimationsEnabled(bool enabled) {
    s_animationsEnabled = enabled;
}

bool animationsEnabled() {
    return s_animationsEnabled;
}

void setAnimationSpeed(float speed) {
    s_animationSpeed = speed > 0.f ? speed : 1.f;
}

float animationSpeed() {
    return s_animationSpeed;
}

} // namespace PandaUI
