# The look of an interface

An untouched interface looks like the editor. Three things change it.

| | Changes | Where |
|---|---|---|
| **Font** | every text | `Bamboo::UI::registerFont`, `Label::defaultAppearance().font` |
| **Appearance** | the colors, plates, images and sizes of a widget | `Button::defaultAppearance()`, `setAppearance` |
| **Layer** | the background, corners, border and shadow of any view | `view->layer()` |

## Font

A `.ttf`, `.otf` or `.ttc` in `Assets/`, taken by a `FontHandle` field. Set it before the first widget is
made:

```cpp
#include <Bamboo/UI/FontAPI.hpp>

const PandaUI::FontFamily family = Bamboo::UI::registerFont(m_uiFont); // a FontHandle field
PandaUI::Label::defaultAppearance().font = PandaUI::Font(16.f, PandaUI::FontWeight::Regular, family);
for (PandaUI::ButtonStyle style : {PandaUI::ButtonStyle::Neutral, PandaUI::ButtonStyle::Accent}) {
    PandaUI::Button::defaultAppearance(style).font = PandaUI::Font(16.f, PandaUI::FontWeight::Bold, family);
}
```

- One label: `label->setFont(Bamboo::UI::font(handle, 24.f))`.
- One file is one weight. A letter the font lacks comes from the built-in one, Inter Display.

## Appearance

`Widget::defaultAppearance()` is the look of every widget made from now on; `setAppearance` changes one.

```cpp
using namespace PandaUI;
ButtonAppearance plate = Button::defaultAppearance(ButtonStyle::Neutral);
const EdgeInsets caps(18.f, 18.f, 18.f, 18.f); // the corners of the image that keep their size
plate.normal.layer = LayerStyle(Color::clear()).withImage(LayerImage(m_plate, caps));
plate.hovered.layer = LayerStyle(Color::clear()).withImage(LayerImage(m_plateHovered, caps));
plate.highlighted.layer = LayerStyle(Color::clear()).withImage(LayerImage(m_platePressed, caps));
plate.normal.titleColor = Color(0xF2E2B8FF);
plate.font = Font(17.f, FontWeight::Bold, family);
plate.padding = EdgeInsets(8.f, 22.f, 8.f, 22.f); // top, left, bottom, right
plate.minHeight = 40.f;
plate.cornerRadius = CornerRadii(0.f); // the image has its own shape
plate.borderWidth = 0.f;
plate.titleShadow = TextShadow(Point(0.f, 1.f), Color(0.f, 0.f, 0.f, 0.6f));
Button::defaultAppearance(ButtonStyle::Neutral) = plate; // every neutral button from now on
```

- The structure is named after its widget: `SliderAppearance`, `TextFieldAppearance`… It stands in the
  header of the widget.
- A color is a literal, `Color(0xC9A227FF)`, or a token of the theme, `ThemeColor::accent`;
  `withShade(0.15f)` lightens a token. In your own `draw`: `ThemeColor::textDim.resolve()`.

## Layer

| | |
|---|---|
| fill | `setBackgroundColor`, `setBackgroundGradient(LayerGradient(start, end, direction))` |
| image | `setBackgroundImage(LayerImage(texture, capInsets, tint))`: the insets keep the corners of a plate |
| corners | `setCornerRadius(r)`, `setCornerRadii(CornerRadii::top(r))` |
| border, shadow | `setBorderWidth`, `setBorderColor`, `setShadow(Shadow::popover)` |

On the view itself: `setAlpha` fades it with everything in it, `setClipsToBounds(true)` cuts what
stands out of its corners. On a label: `setTextOutline(TextOutline(1.5f, color))`,
`setTextShadow(TextShadow(offset, color))`.

A texture for a plate: `TextureAPI::readPixelsRGBA8` reads a `TextureHandle` field,
`UI::createTextureRGBA8` makes the image. Switch **Compressed** off for it in the inspector.
