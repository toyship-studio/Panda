#include "PandaUI/Elements/ImageView.hpp"

#include "PandaUI/Runtime/Context.hpp"
#include "PandaUI/Rendering/UIRenderer.hpp"

#include <algorithm>
#include <utility>

namespace PandaUI {

ImageView::ImageView()
    : m_image()
    , m_tintColor(Color(0xFFFFFFFF))
    , m_contentMode(ImageContentMode::ScaleToFill) {
    setBackgroundColor(Color(0x00000000));
}

ImageView::ImageView(TextureHandle image)
    : ImageView() {
    setImage(image);
}

void ImageView::setImage(TextureHandle image) {
    // Idempotency: the setters are called every frame (the scene viewport texture) — the same texture
    // must not dirty the layout, otherwise there is a layout pass on every frame.
    if (m_image.id == image.id) { return; }
    m_image = image;
    invalidateIntrinsicContentSize();
}

void ImageView::setTintColor(ThemeColor color) {
    m_tintColor = color;
    setNeedsDisplay();
}

void ImageView::setContentMode(ImageContentMode contentMode) {
    m_contentMode = contentMode;
    setNeedsDisplay();
}

void ImageView::setFlippedVertical(bool flip) {
    if (m_flipVertical == flip) { return; }
    m_flipVertical = flip;
    setNeedsDisplay();
}

Size ImageView::intrinsicContentSize() const {
    return m_image ? m_image.size : View::intrinsicContentSize();
}

void ImageView::draw(Rect bounds) {
    Context *context = getContext();
    if (!m_image || !context) { return; }

    const Size textureSize = m_image.size;
    if (bounds.size.width <= 0.f || bounds.size.height <= 0.f || textureSize.width <= 0.f ||
        textureSize.height <= 0.f) {
        return;
    }

    float drawWidth = bounds.size.width;
    float drawHeight = bounds.size.height;
    float u0 = 0.f;
    float u1 = 1.f;
    float v0 = 0.f;
    float v1 = 1.f;
    if (m_contentMode == ImageContentMode::ScaleAspectFit || m_contentMode == ImageContentMode::ScaleAspectFill) {
        const float scaleX = bounds.size.width / static_cast<float>(textureSize.width);
        const float scaleY = bounds.size.height / static_cast<float>(textureSize.height);
        const float scale =
            m_contentMode == ImageContentMode::ScaleAspectFit ? std::min(scaleX, scaleY) : std::max(scaleX, scaleY);
        drawWidth = static_cast<float>(textureSize.width) * scale;
        drawHeight = static_cast<float>(textureSize.height) * scale;
        if (m_contentMode == ImageContentMode::ScaleAspectFill) {
            const float textureRatio = static_cast<float>(textureSize.width) / static_cast<float>(textureSize.height);
            const float boundsRatio = bounds.size.width / bounds.size.height;
            if (textureRatio > boundsRatio) {
                const float visibleWidth = boundsRatio / textureRatio;
                u0 = (1.f - visibleWidth) * 0.5f;
                u1 = 1.f - u0;
            } else {
                const float visibleHeight = textureRatio / boundsRatio;
                v0 = (1.f - visibleHeight) * 0.5f;
                v1 = 1.f - v0;
            }
            drawWidth = bounds.size.width;
            drawHeight = bounds.size.height;
        }
    } else if (m_contentMode == ImageContentMode::Center) {
        drawWidth = std::min(static_cast<float>(textureSize.width), bounds.size.width);
        drawHeight = std::min(static_cast<float>(textureSize.height), bounds.size.height);
        if (drawWidth < static_cast<float>(textureSize.width)) {
            const float visibleWidth = drawWidth / static_cast<float>(textureSize.width);
            u0 = (1.f - visibleWidth) * 0.5f;
            u1 = 1.f - u0;
        }
        if (drawHeight < static_cast<float>(textureSize.height)) {
            const float visibleHeight = drawHeight / static_cast<float>(textureSize.height);
            v0 = (1.f - visibleHeight) * 0.5f;
            v1 = 1.f - v0;
        }
    }

    const float x = bounds.origin.x + (bounds.size.width - drawWidth) * 0.5f;
    const float y = bounds.origin.y + (bounds.size.height - drawHeight) * 0.5f;

    if (m_flipVertical) { std::swap(v0, v1); } // FBO render-to-texture arrives flipped in Y

    UIRenderer::RectData rect;
    rect.center = {x + drawWidth * 0.5f, y + drawHeight * 0.5f};
    rect.size = Size(drawWidth, drawHeight);
    rect.color = m_tintColor.resolve();
    rect.texture = m_image;
    rect.textureCoords.origin = Point(u0, v1);
    rect.textureCoords.size = Size(u1 - u0, v0 - v1);
    context->getRenderer().drawRect(rect);
}

} // namespace PandaUI
