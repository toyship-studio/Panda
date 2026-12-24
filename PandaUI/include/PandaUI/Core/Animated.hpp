#pragma once

#include "PandaUI/Core/Base.hpp"

#include <algorithm>
#include <memory>

namespace PandaUI {

class View;
struct AnimatedState;

// The numbers a value is made of, up to four: what an animation adds to on the way. A color is
// counted with its alpha multiplied in, so that one that fades in from nothing keeps its hue.
namespace AnimatedNumbers {

    inline int unpack(float value, float *numbers) {
        numbers[0] = value;
        return 1;
    }
    inline void pack(const float *numbers, float &value) {
        value = numbers[0];
    }
    inline int unpack(Point value, float *numbers) {
        numbers[0] = value.x;
        numbers[1] = value.y;
        return 2;
    }
    inline void pack(const float *numbers, Point &value) {
        value = Point(numbers[0], numbers[1]);
    }
    inline int unpack(Size value, float *numbers) {
        numbers[0] = value.width;
        numbers[1] = value.height;
        return 2;
    }
    inline void pack(const float *numbers, Size &value) {
        value = Size(numbers[0], numbers[1]);
    }
    inline int unpack(const Rect &value, float *numbers) {
        numbers[0] = value.origin.x;
        numbers[1] = value.origin.y;
        numbers[2] = value.size.width;
        numbers[3] = value.size.height;
        return 4;
    }
    inline void pack(const float *numbers, Rect &value) {
        value = Rect(numbers[0], numbers[1], numbers[2], numbers[3]);
    }
    inline int unpack(Color value, float *numbers) {
        numbers[0] = value.r * value.a;
        numbers[1] = value.g * value.a;
        numbers[2] = value.b * value.a;
        numbers[3] = value.a;
        return 4;
    }
    inline void pack(const float *numbers, Color &value) {
        const float alpha = std::clamp(numbers[3], 0.f, 1.f);
        value = alpha > 0.f ? Color(numbers[0] / alpha, numbers[1] / alpha, numbers[2] / alpha, alpha)
                            : Color(0.f, 0.f, 0.f, 0.f);
    }

} // namespace AnimatedNumbers

// What Animated is of any type: the link of a value to the view that draws from it and to what
// moves it.
class AnimatedValue {
public:
    AnimatedValue(const AnimatedValue &) = delete;
    AnimatedValue &operator=(const AnimatedValue &) = delete;

protected:
    explicit AnimatedValue(View &owner);
    ~AnimatedValue();
    // The value went from the numbers `before` to `after`: the view is drawn anew, and inside an
    // animate() — on its way.
    void changed(const float *before, const float *after, int count);
    // What the running animations still owe the value, to add to its numbers; null — it is at rest.
    const float *owed() const;

private:
    View &m_owner;
    std::shared_ptr<AnimatedState> m_state; // none until something moves the value
};

// A value of a view's own that it draws from — the filled share of a bar, the angle of a hand,
// the color of a mark — shown on its way when it is set inside animate() (a custom animatable
// property of a CALayer, the animatableData of SwiftUI). The view keeps it as a member, sets it
// where it set a plain field, and draws from presented():
//
//     Animated<float> m_progress{*this, 0.f};
//     void setProgress(float progress) { m_progress = progress; }
//     void draw(Rect bounds) override { fill(bounds.size.width * m_progress.presented()); }
//
// value() is where it is — what the logic reads; presented() is what is drawn now. A float, a
// Point, a Size, a Rect or a Color. A view that is not shown yet has it at its value at once.
template<typename T>
class Animated final : private AnimatedValue {
public:
    explicit Animated(View &owner, T value = T())
        : AnimatedValue(owner)
        , m_value(value) {}

    const T &value() const {
        return m_value;
    }
    operator const T &() const {
        return m_value;
    }
    T presented() const {
        const float *rest = owed();
        if (rest == nullptr) { return m_value; }
        float numbers[4] = {};
        const int count = AnimatedNumbers::unpack(m_value, numbers);
        for (int index = 0; index < count; ++index) { numbers[index] += rest[index]; }
        T shown = m_value;
        AnimatedNumbers::pack(numbers, shown);
        return shown;
    }

    void set(const T &value) {
        float before[4] = {};
        float after[4] = {};
        AnimatedNumbers::unpack(m_value, before);
        const int count = AnimatedNumbers::unpack(value, after);
        m_value = value;
        changed(before, after, count);
    }
    Animated &operator=(const T &value) {
        set(value);
        return *this;
    }

private:
    T m_value;
};

} // namespace PandaUI
