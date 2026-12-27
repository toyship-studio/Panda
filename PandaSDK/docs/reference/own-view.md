# A view of your own

A class derived from `View`, or from any widget, that draws, takes the pointer or says its size.

```cpp
#include <PandaUI/PandaUI.hpp>

#include <algorithm>

// A meter: a bar that a press sets.
class Meter final : public PandaUI::View {
public:
    void setValue(float value) {
        m_value = std::clamp(value, 0.f, 1.f);
        setNeedsDisplay();
    }

    PandaUI::Size intrinsicContentSize() const override {
        return {160.f, 12.f};
    }

    bool pointerDown(PandaUI::PointerEvent &event) override {
        setValue(event.locationInView(this).x / getBounds().width());
        return true;
    }

protected:
    void draw(PandaUI::Rect bounds) override {
        const float radius = bounds.height() / 2.f;
        const PandaUI::Rect bar(0.f, 0.f, bounds.width() * m_value, bounds.height());
        PandaUI::UIRenderer &renderer = getContext()->getRenderer();
        renderer.drawRoundedRect(bounds, radius, PandaUI::Color(1.f, 1.f, 1.f, 0.15f));
        renderer.drawRoundedRect(bar, radius, PandaUI::Color(0.25f, 0.62f, 0.98f));
    }

private:
    float m_value = 0.5f;
};
```

| Override | For |
|---|---|
| `draw(bounds)` | the picture, under the subviews. `setNeedsDisplay()` asks for a new one |
| `intrinsicContentSize()` | the size it asks for. `NO_INTRINSIC_METRIC` leaves a direction to the subviews; `invalidateIntrinsicContentSize()` when it changes |
| `sizeThatFits(size)` | a height that depends on the width |
| `layoutSubviews()` | subviews placed by hand: `mark->setFrame(…)` |
| `pointerDown`, `pointerMove`, `pointerUp`, `scroll`, `keyDown` | input. `true` takes the event; who took a press gets its moves and its release |
| `setHighlighted`, `setSelected`, `setEnabled` | the states of a control. Call the one of the base class first |
| `performPrimaryAction()` | what a click, Space and Enter do |

- **Coordinates** are the view's own, in points, from its top left corner.
  `event.locationInView(this)` is the place of an event in them.
- **The renderer** draws rectangles, borders, gradients, shadows, images, lines, triangles and text, and
  keeps a stack of clips, transforms and opacities: `include/PandaUI/Rendering/UIRenderer.hpp`.
- In [C](languages/c.md), [Swift](languages/swift.md), [Rust](languages/rust.md) and
  [Zig](languages/zig.md) the methods are the same.
