# The UI of a game

Scripts build their interface with PandaUI directly: the SDK carries the library and its headers,
`#include <PandaUI/PandaUI.hpp>`; the fonts and the textures of the project come to it through
`Bamboo/UI/`. This page says how a screen is built, how a view of one's own is written, and how
the UI is made to look like your game rather than like the editor. The widgets themselves —
`Label`, `Button`, `TextField`, `Switch`, `Slider`, `ProgressView`, `SegmentedControl`, `Stepper`,
`Combobox`, `ListView`, `TreeView`, `CollectionView`, `TabView`, `CollapsibleSection`, `Menu`,
`Dialog`, `Tooltip`, `ScrollView`, `StackView`, `Panel`, `ImageView` — are documented in their
headers under `include/PandaUI/Elements/`.

The code here is C++. A project in another language has the same classes with the same methods,
in the words of that language: [Swift](scripting-swift.md), [Rust](scripting-rust.md),
[C](scripting-c.md), [Zig](scripting-zig.md).

## A screen

A script builds the views and gives the root one to the window:

```cpp
#include <Bamboo/Bamboo.hpp>
#include <Bamboo/Script.hpp>
#include <Bamboo/WorldAPI.hpp>
#include <PandaUI/PandaUI.hpp>

class Menu final : public Bamboo::Script {
public:
    Bamboo::WorldHandle firstLevel;

    PANDA_FIELDS_BEGIN(Menu)
    PANDA_FIELD(firstLevel)
    PANDA_FIELDS_END

    void start() override {
        auto title = std::make_shared<PandaUI::Label>("Hello");
        title->setFont(PandaUI::Font::boldSystemFont(28.f));
        title->setTextAlignment(PandaUI::TextAlignment::Center);
        auto play = std::make_shared<PandaUI::Button>("Play");
        play->setOnClick([this](PandaUI::Button &) { Bamboo::WorldAPI::load(firstLevel); });

        auto column = PandaUI::StackView::vertical(12.f);
        column->layout().setPadding(24.f);
        column->addArrangedSubview(title);
        column->addArrangedSubview(play);
        PandaUI::Window::main().setRootView(column);
    }

    void shutdown() override {
        PandaUI::Window::main().setRootView(nullptr);
    }
};

REGISTER_SCRIPT(Menu)
```

The library is made after UIKit: `View` is what `UIView` is, `Label` — `UILabel`, `StackView` —
`UIStackView`; a method has the name and does the work it has there, and a property — `alpha`,
`transform`, `contentOffset` — is a pair, `setAlpha` and `getAlpha`. Who has made a screen for iOS
reads this one at sight, and what the headers leave unsaid the documentation of UIKit says. What
is not as there:

| UIKit | PandaUI |
|---|---|
| Auto Layout | Flexbox: `view->layout()` holds the size of a view, its margins and paddings and how it shares the room (`setFlexGrow`), as CSS has them. A `StackView` is a row or a column, and is enough for most screens. A view is placed by hand with `setFrame` or `setCenter` — it leaves the flow then — and one that places its subviews itself does it in `layoutSubviews` |
| `contentInset` of a scroll view | its padding: `scroll->layout().setPadding(16.f)` |
| `setCustomSpacing(_:after:)` | the margin of the view the space comes after |
| `UIViewController`, `UIWindow` | a screen is a view, and `Window` shows the one given to it |
| target–action, delegates | functions: `setOnClick`, `addAction(ControlEvent::ValueChanged, …)`, `setOnScroll`; a collection is given a structure of functions for its data source |
| `UITouch`, gesture recognizers | the pointer, one for a mouse and a finger: `pointerDown`, `pointerMove`, `pointerUp`, `longPress` of a view |
| a dynamic `UIColor`, `tintColor` | `ThemeColor` and the appearances of the widgets, below |
| `layoutSubviews`, called before the subviews are laid out | after them: what is placed there is where it was put in the same frame |

An attributed text, a field for a password and a scroll view that turns pages are not there.

Changes made inside `animate` are shown on their way — a frame the layout gave, `alpha`,
`transform`, a color of a layer:

```cpp
PandaUI::animate(PandaUI::Animation::spring(0.35f, 0.4f), [title] { title->setScale(1.2f); });
```

## A view of one's own

A class derived from `View`, or from any widget, draws by itself, takes the pointer or the keys,
says its own size:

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

- **Coordinates.** A view has its own: from its top left corner, in points, `getBounds()` around
  all of it. In them are the frames of its subviews, what it draws and the points it is asked
  about. Where the view is, and what scales and turns it, it need not know. An event has the
  place in the window (`position`); `event.locationInView(this)` is the place in the view, and
  `convertPointToView` goes between two views. Those of a scroll view are the ones of its
  content.
- **Drawing.** `draw(bounds)` draws over the layer of the view — its background, its border — and
  under its subviews, with the renderer of the window: rectangles, plain and rounded, their
  borders, gradients and shadows, images, lines, triangles, text, and a clip, a transform and an
  opacity that are pushed and popped (`include/PandaUI/Rendering/UIRenderer.hpp`). What was drawn
  stays until it is asked for anew: a view whose picture changes says `setNeedsDisplay()`.
- **Size.** `intrinsicContentSize()` is the size the view asks for by what it shows, its padding
  included; it gets it where the layout says no other. A view whose height depends on the width
  it has answers `sizeThatFits(size)`. A view with subviews may say a size as well: the method of
  its base class answers with what they need, `NO_INTRINSIC_METRIC` leaves a direction to them.
  When what the view shows becomes larger or smaller it calls `invalidateIntrinsicContentSize()`.
  `sizeToFit()` gives a view placed by hand the size it asks for.
- **Subviews placed by hand** are placed in `layoutSubviews()`, called when the size of the view
  or of what is in it has changed: `mark->setFrame(…)`.
- **The pointer and the keys.** `pointerDown`, `pointerMove`, `pointerUp`, `keyDown`, `scroll`
  return `true` when the view takes the event; the view that took a press gets the moves and the
  release of it. The header of `View` says when each method is called — the ones of a drag, of
  the focus, of the theme and of the window among them.
- **States of a control.** A `Control` — a button, a switch, one of your own — is highlighted,
  selected and disabled by `setHighlighted`, `setSelected` and `setEnabled`, which the library
  calls too: a control that looks otherwise in a state overrides the setter. `performPrimaryAction()`
  is what a click, Space and Enter do.

  ```cpp
  // A button that sinks a little under a finger.
  class SinkingButton final : public PandaUI::Button {
  public:
      using Button::Button;

      void setHighlighted(bool highlighted) override {
          Button::setHighlighted(highlighted);
          PandaUI::animate(PandaUI::Animation::easeOut(0.1f), [&] { setScale(highlighted ? 0.96f : 1.f); });
      }
  };
  ```

## The look

Three levers, from the strongest to the finest:

| Lever | What it changes | Where |
|---|---|---|
| **Fonts** | The face of every text | `Bamboo::UI::font`, `Label::defaultAppearance().font` |
| **Appearances** | The colors, plates, images and geometry of every widget | `Widget::defaultAppearance()`, `setAppearance` |
| **Layer** | The visual layer of any view: color, gradient, image, corners, border, shadow, clip | `view->layer()` |

## Fonts

A `.ttf`, `.otf` or `.ttc` under `Assets/` is a font asset; a script takes it through a
`FontHandle` field and `Bamboo::UI::font(handle, size)` gives a `PandaUI::Font`
([Scripting](scripting.md), "Fonts in the UI"). To make it the face of the whole UI, set it once at start,
before the first widget is created:

```cpp
#include <Bamboo/UI/FontAPI.hpp>

const PandaUI::FontFamily family = Bamboo::UI::registerFont(m_uiFont); // a FontHandle field
PandaUI::Label::defaultAppearance().font = PandaUI::Font(16.f, PandaUI::FontWeight::Regular, family);
for (PandaUI::ButtonStyle style : {PandaUI::ButtonStyle::Neutral, PandaUI::ButtonStyle::Accent}) {
    PandaUI::Button::defaultAppearance(style).font = PandaUI::Font(16.f, PandaUI::FontWeight::Bold, family);
}
```

One font file is one weight; a character the face lacks is drawn with the built-in font.

Without a font of its own a game writes with the built-in one (Inter Display) in three weights —
`FontWeight::Regular`, `Medium` and `Bold`; a weight is rasterized when a text first uses it, so
a UI written in one weight pays for one. The glyphs are rasterized for the density of the screen
(a phone, a Retina display: twice as large as on a plain monitor), so text is as sharp as the
screen is; a title several times larger than body text is drawn from the same glyphs enlarged
and is softer for it.

## Appearances

Every widget carries a struct of its look next to its class: `ButtonAppearance`,
`TextFieldAppearance`, `SwitchAppearance`, `SliderAppearance`, `ProgressViewAppearance`,
`SegmentedControlAppearance`, `StepperAppearance`, `ComboboxAppearance`, `ListViewAppearance`,
`TreeViewAppearance`, `CollectionViewAppearance`, `TabViewAppearance`,
`CollapsibleSectionAppearance`, `MenuAppearance`, `DialogAppearance`, `ModalAppearance`,
`TooltipAppearance`, `PropertyRowAppearance`, `LabelAppearance`. Inside: the colors per state, the
plates (`LayerStyle`: a fill, a gradient or an image, a border), the fonts and the geometry —
heights, paddings, radii, border widths.

- `Widget::defaultAppearance()` is the look of every instance created **from now on**. Edit it at
  start and the whole game follows; the editor's look is the default, so an untouched game looks
  like the editor.
- `widget->setAppearance(appearance)` restyles one instance.
- `ButtonStyle` is a preset: `Button::defaultAppearance(ButtonStyle::Accent)` is what an accent
  button looks like; `ButtonSize` lays its metrics (`Button::defaultMetrics(size)`) over it.
- Colors are `ThemeColor`: a theme token (`ThemeColor::accent`) follows the theme, a literal
  (`Color(0xC9A227FF)`) is yours; `ThemeColor::withShade(0.15f)` lightens a token for a hover
  tone, a negative value darkens it. A token is the only way to name a color of the theme; when a
  plain `Color` is needed right now, in your own `draw()` for example, resolve it:
  `ThemeColor::textDim.resolve()`. `Theme::current()` is the whole theme as values, for a color
  derived from several, not for storing.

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

## Layer: the layer of a view

`view->layer()` is what CALayer is to a UIView; every view has one, a `Panel` is nothing but
one.

- **Fill**: `setBackgroundColor(color)`, or `setBackgroundGradient(LayerGradient(start, end,
  GradientDirection::TopToBottom))`.
- **Image**: `setBackgroundImage(LayerImage(texture, capInsets, tint))` over the fill. Zero
  insets stretch the texture; insets in texture pixels make nine slices — the corners keep their
  size, the edges stretch along one axis, the center along both (a frame, a plate, a HUD bar from one
  small image). `LayerImage::textureCoords` picks a part of an atlas, `scale` is texture pixels
  per point for a @2x image.
- **Corners**: `setCornerRadius(r)` or `setCornerRadii(CornerRadii::top(r))` and the like per
  corner.
- **Border** inside the bounds: `setBorderWidth`, `setBorderColor`. **Shadow**:
  `setShadow(Shadow::popover)` or your own `ShadowStyle`.
- **Opacity**: `setAlpha` (0..1) is of the view with everything in it — its text or picture and
  its subviews fade with it: a title that fades out, a button there is nothing to do with. At 0
  the view is not drawn and takes no touch.
- **Clip**: `setClipsToBounds(true)` keeps the subviews inside; with a corner radius the clip is
  rounded too (a list inside a rounded card ends at the corners).

Text has its own decorations on `Label`: `setTextOutline(TextOutline(1.5f, color))` and
`setTextShadow(TextShadow(offset, color))` — HUD text over any scene.

## Textures for the UI

`Bamboo::UI::createTextureRGBA8(pixels, width, height)` (`Bamboo/UI/TextureAPI.hpp`) makes a UI
texture from pixels; `Bamboo::TextureAPI::readPixelsRGBA8` (`Bamboo/Assets/TextureAPI.hpp`) reads
the pixels of a texture asset, so a plate drawn in an image editor and dropped into `Assets/`
becomes a nine-slice through a `TextureHandle` field (the pixels of a compressed texture carry
the loss of the compression: switch Compressed off in the inspector of such an image). `destroyTexture` frees one; everything goes
with the scripts on Stop.

## The gallery

The PandaUI gallery (`PandaUI/examples/gallery`; in the editor **Help → UI Gallery**) shows every
element of the library with a live example under the theme in use. Its section **Skins** shows the
same controls with the editor look and with a "Fantasy" skin — nine-slice plates drawn at start, a
serif face of the system, outlines, gradients and a rounded clip — built only with the means above
(`PandaUI/examples/gallery/src/Sections/SkinsSection.cpp`).
