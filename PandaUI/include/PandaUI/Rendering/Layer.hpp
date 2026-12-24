#pragma once

#include "PandaUI/Core/Base.hpp"
#include "PandaUI/Core/Style.hpp"
#include "PandaUI/Core/TextureHandle.hpp"
#include "PandaUI/Core/Theme.hpp"

#include <glm/glm.hpp>

#include <optional>

namespace PandaUI {

class UIRenderer;
class View;

// An image on a layer: a texture, or a part of it, drawn as one stretched quad or in nine slices —
// the corners keep their size, the edges stretch along one axis, the center along both (UIKit's
// resizableImage). The caps are in texture pixels; scale is texture pixels per point (2 for a @2x
// image). The tint multiplies the image: white leaves it as it is, a theme token follows the theme.
struct LayerImage {
    TextureHandle texture;
    Rect textureCoords = Rect(0.f, 0.f, 1.f, 1.f); // the part of the texture (an atlas), in UV
    EdgeInsets capInsets;
    float scale = 1.f;
    ThemeColor tint = Color::white();

    LayerImage() = default;
    explicit LayerImage(TextureHandle texture, EdgeInsets capInsets = {}, ThemeColor tint = Color::white())
        : texture(texture)
        , capInsets(capInsets)
        , tint(tint) {}

    bool isVisible() const {
        return texture.isValid();
    }
    explicit operator bool() const {
        return isVisible();
    }
};

enum class GradientDirection : uint8_t {
    TopToBottom,
    LeftToRight,
    TopLeftToBottomRight,
    TopRightToBottomLeft,
};

// A two-color linear gradient over the shape of the layer; drawn instead of the background color.
struct LayerGradient {
    ThemeColor start;
    ThemeColor end;
    GradientDirection direction = GradientDirection::TopToBottom;

    LayerGradient() = default;
    LayerGradient(ThemeColor start, ThemeColor end, GradientDirection direction = GradientDirection::TopToBottom)
        : start(start)
        , end(end)
        , direction(direction) {}
};

// The visual layer of a view — what CALayer is to a UIView: the background (a color, a gradient or
// an image), the corners, the border, the shadow, the opacity and the clip. Every view has one
// (View::layer()); the widgets set theirs from their appearance, a game styles any view through
// it. Colors are ThemeColor: a theme token is resolved every time the layer draws, a literal
// stays as given.
class Layer final {
public:
    explicit Layer(View *owner = nullptr);

    /* ------------------------------ Background ------------------------------ */

    // Set inside animate() (Core/Animation.hpp), the color of the background and that of the
    // border go from what they were to what they are set to.
    void setBackgroundColor(ThemeColor color);
    const ThemeColor &backgroundColor() const { // what it is now — backgroundColor().resolve()
        return m_backgroundColor;
    }

    // A gradient replaces the background color while it is set; std::nullopt takes it away.
    void setBackgroundGradient(std::optional<LayerGradient> gradient);
    void clearBackgroundGradient();
    const std::optional<LayerGradient> &backgroundGradient() const {
        return m_backgroundGradient;
    }

    // An image over the background color (a color under a translucent image shows through); the
    // border is drawn on top. The corner radius does not cut the image — the image has its own shape;
    // masksToBounds with a radius rounds it like everything inside the view.
    void setBackgroundImage(LayerImage image);
    void setBackgroundImage(TextureHandle texture, EdgeInsets capInsets = {}, ThemeColor tint = Color::white());
    void clearBackgroundImage();
    const LayerImage &backgroundImage() const {
        return m_backgroundImage;
    }

    /* ------------------------------ Shape ------------------------------ */

    void setCornerRadius(float cornerRadius); // every corner
    void setCornerRadii(CornerRadii radii);   // a tab, a segment: round on some sides only
    float cornerRadius() const {              // the common radius; the largest one when they differ
        return m_cornerRadii.isUniform() ? m_cornerRadii.topLeft : m_cornerRadii.max();
    }
    CornerRadii cornerRadii() const {
        return m_cornerRadii;
    }

    void setBorderWidth(float borderWidth); // inside the bounds, like CALayer
    float borderWidth() const {
        return m_borderWidth;
    }
    void setBorderColor(ThemeColor color);
    const ThemeColor &borderColor() const {
        return m_borderColor;
    }

    // The shadow under the layer, as a CALayer has it: its color — black unless set —, how much
    // of it is there — 0..1, none unless set —, where it falls from the layer and how far it is
    // blurred; the spread makes it larger than the layer before the blur. A layer with nothing of
    // these set casts no shadow. setShadow gives a whole one: a style of Shadow::* (Style.hpp) or
    // any, there in full.
    void setShadow(const ShadowStyle &shadow);
    void setShadowColor(Color color);
    Color shadowColor() const {
        return m_shadowColor;
    }
    void setShadowOpacity(float opacity);
    float shadowOpacity() const {
        return m_shadowOpacity;
    }
    void setShadowOffset(Point offset);
    Point shadowOffset() const {
        return m_shadowOffset;
    }
    void setShadowRadius(float radius);
    float shadowRadius() const {
        return m_shadowRadius;
    }
    void setShadowSpread(float spread);
    float shadowSpread() const {
        return m_shadowSpread;
    }

    /* ------------------------------ Compositing ------------------------------ */

    // How much of the view is there, 0..1: the layer, what the view draws — its text, its
    // picture — and its subviews alike (View::render gives it to the renderer; the layer
    // draws itself in full). At 0 the view is not drawn and takes no input. View::setAlpha
    // sets the same.
    void setOpacity(float opacity);
    float opacity() const {
        return m_opacity;
    }

    // The subviews and the drawing of the view stay inside its bounds; the corner radii round the
    // clip too, each corner its own. View::setClipsToBounds sets the same.
    void setMasksToBounds(bool masksToBounds);
    bool masksToBounds() const {
        return m_masksToBounds;
    }

private:
    void setOwner(View *owner);
    void invalidate();
    // Draws the layer into the frame: the view does, before what it draws by itself (View::render).
    // `backgroundOwed` and `borderOwed` — what the animations still owe the two colors (four
    // numbers each, the alpha multiplied in), added to them; null — the colors as they are.
    void draw(
        UIRenderer &renderer, Rect frame, const float *backgroundOwed = nullptr, const float *borderOwed = nullptr
    ) const;

    View *m_owner;
    ThemeColor m_backgroundColor;
    std::optional<LayerGradient> m_backgroundGradient;
    LayerImage m_backgroundImage;
    float m_opacity;
    bool m_masksToBounds;
    CornerRadii m_cornerRadii;
    float m_borderWidth;
    ThemeColor m_borderColor;
    Color m_shadowColor;
    float m_shadowOpacity;
    Point m_shadowOffset;
    float m_shadowRadius;
    float m_shadowSpread;

    friend class View;
};

} // namespace PandaUI
