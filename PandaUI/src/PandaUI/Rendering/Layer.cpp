#include "PandaUI/Rendering/Layer.hpp"

#include "PandaUI/Rendering/UIRenderer.hpp"
#include "PandaUI/Core/View.hpp"

#include <algorithm>

namespace PandaUI {

namespace {

    // The color with what an animation still owes it, counted with the alpha multiplied in.
    Color presentedColor(Color color, const float *owed) {
        if (owed == nullptr || (owed[0] == 0.f && owed[1] == 0.f && owed[2] == 0.f && owed[3] == 0.f)) { return color; }
        const float alpha = std::clamp(color.a + owed[3], 0.f, 1.f);
        if (alpha <= 0.f) { return Color(0.f, 0.f, 0.f, 0.f); }
        return Color(
            std::clamp((color.r * color.a + owed[0]) / alpha, 0.f, 1.f),
            std::clamp((color.g * color.a + owed[1]) / alpha, 0.f, 1.f),
            std::clamp((color.b * color.a + owed[2]) / alpha, 0.f, 1.f),
            alpha
        );
    }

} // namespace

Layer::Layer(View *owner)
    : m_owner(owner)
    // Transparent default: a regular View/Panel is a layout container, not a "plate".
    // An opaque white forced every wrapper to reset the background manually.
    , m_backgroundColor(Color(0.f, 0.f, 0.f, 0.f))
    , m_backgroundGradient()
    , m_backgroundImage()
    , m_opacity(1.f)
    , m_masksToBounds(false)
    , m_cornerRadii()
    , m_borderWidth(0.f)
    , m_borderColor(Color(0.f, 0.f, 0.f, 0.f))
    , m_shadowColor(Color(0.f, 0.f, 0.f, 1.f))
    , m_shadowOpacity(0.f)
    , m_shadowOffset()
    , m_shadowRadius(0.f)
    , m_shadowSpread(0.f) {}

void Layer::setOwner(View *owner) {
    m_owner = owner;
}

void Layer::setBackgroundColor(ThemeColor color) {
    // Inside an animate() the color goes from what it was (View::layerColorChanged).
    const bool shown = m_owner != nullptr && m_owner->showsChanges();
    const Color before = shown ? m_backgroundColor.resolve() : Color();
    m_backgroundColor = color;
    invalidate();
    if (shown) { m_owner->layerColorChanged(false, before, m_backgroundColor.resolve()); }
}

void Layer::setBackgroundGradient(std::optional<LayerGradient> gradient) {
    if (!gradient && !m_backgroundGradient) { return; }
    m_backgroundGradient = std::move(gradient);
    invalidate();
}

void Layer::clearBackgroundGradient() {
    setBackgroundGradient(std::nullopt);
}

void Layer::setBackgroundImage(LayerImage image) {
    m_backgroundImage = image;
    invalidate();
}

void Layer::setBackgroundImage(TextureHandle texture, EdgeInsets capInsets, ThemeColor tint) {
    setBackgroundImage(LayerImage(texture, capInsets, tint));
}

void Layer::clearBackgroundImage() {
    if (!m_backgroundImage) { return; }
    m_backgroundImage = LayerImage();
    invalidate();
}

void Layer::setOpacity(float opacity) {
    const float nextOpacity = std::clamp(opacity, 0.f, 1.f);
    if (m_opacity == nextOpacity) { return; }
    m_opacity = nextOpacity;
    invalidate();
}

void Layer::setMasksToBounds(bool masksToBounds) {
    if (m_masksToBounds == masksToBounds) { return; }
    m_masksToBounds = masksToBounds;
    invalidate();
}

void Layer::setCornerRadius(float cornerRadius) {
    setCornerRadii(CornerRadii(std::max(0.f, cornerRadius)));
}

void Layer::setCornerRadii(CornerRadii radii) {
    radii.topLeft = std::max(0.f, radii.topLeft);
    radii.topRight = std::max(0.f, radii.topRight);
    radii.bottomRight = std::max(0.f, radii.bottomRight);
    radii.bottomLeft = std::max(0.f, radii.bottomLeft);
    if (m_cornerRadii == radii) { return; }
    m_cornerRadii = radii;
    invalidate();
}

void Layer::setBorderWidth(float borderWidth) {
    const float nextBorderWidth = std::max(0.f, borderWidth);
    if (m_borderWidth == nextBorderWidth) { return; }
    m_borderWidth = nextBorderWidth;
    invalidate();
}

void Layer::setBorderColor(ThemeColor color) {
    const bool shown = m_owner != nullptr && m_owner->showsChanges();
    const Color before = shown ? m_borderColor.resolve() : Color();
    m_borderColor = color;
    invalidate();
    if (shown) { m_owner->layerColorChanged(true, before, m_borderColor.resolve()); }
}

void Layer::setShadow(const ShadowStyle &shadow) {
    m_shadowColor = shadow.color;
    m_shadowOpacity = 1.f;
    m_shadowOffset = shadow.offset;
    m_shadowRadius = std::max(0.f, shadow.radius);
    m_shadowSpread = std::max(0.f, shadow.spread);
    invalidate();
}

void Layer::setShadowColor(Color color) {
    if (m_shadowColor == color) { return; }
    m_shadowColor = color;
    invalidate();
}

void Layer::setShadowOpacity(float opacity) {
    const float nextOpacity = std::clamp(opacity, 0.f, 1.f);
    if (m_shadowOpacity == nextOpacity) { return; }
    m_shadowOpacity = nextOpacity;
    invalidate();
}

void Layer::setShadowOffset(Point offset) {
    if (m_shadowOffset.x == offset.x && m_shadowOffset.y == offset.y) { return; }
    m_shadowOffset = offset;
    invalidate();
}

void Layer::setShadowRadius(float radius) {
    const float nextRadius = std::max(0.f, radius);
    if (m_shadowRadius == nextRadius) { return; }
    m_shadowRadius = nextRadius;
    invalidate();
}

void Layer::setShadowSpread(float spread) {
    const float nextSpread = std::max(0.f, spread);
    if (m_shadowSpread == nextSpread) { return; }
    m_shadowSpread = nextSpread;
    invalidate();
}

void Layer::draw(UIRenderer &renderer, Rect frame, const float *backgroundOwed, const float *borderOwed) const {
    // The shadow: as much of its color as its opacity leaves, when it is somewhere to be seen.
    const float shadowAlpha = m_shadowColor.a * m_shadowOpacity;
    if (shadowAlpha > 0.f &&
        (m_shadowRadius > 0.f || m_shadowSpread > 0.f || m_shadowOffset.x != 0.f || m_shadowOffset.y != 0.f)) {
        renderer.drawShadow(
            ShadowStyle{m_shadowColor.withAlpha(shadowAlpha), m_shadowOffset, m_shadowRadius, m_shadowSpread}, frame,
            m_cornerRadii
        );
    }

    // The fill: a gradient while one is set, the color otherwise (the theme of the moment).
    if (m_backgroundGradient) {
        renderer.drawGradient(*m_backgroundGradient, frame, m_cornerRadii);
    } else {
        const Color background = presentedColor(m_backgroundColor.resolve(), backgroundOwed);
        if (background.a > 0.f) { renderer.drawRoundedRect(frame, m_cornerRadii, background); }
    }

    // The image on top of the fill: a frame, a texture, a skin. Its own shape, not the corner radius.
    if (m_backgroundImage && m_backgroundImage.tint.resolve().a > 0.f) { renderer.drawImage(m_backgroundImage, frame); }

    const Color border = presentedColor(m_borderColor.resolve(), borderOwed);
    if (m_borderWidth > 0.f && border.a > 0.f) {
        renderer.drawRoundedRectBorder(frame, m_cornerRadii, m_borderWidth, border);
    }
}

void Layer::invalidate() {
    if (m_owner) { m_owner->setNeedsDisplay(); }
}

} // namespace PandaUI
