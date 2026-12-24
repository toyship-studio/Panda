#pragma once

#include "PandaUI/Core/TextureHandle.hpp"
#include "PandaUI/Core/View.hpp"

namespace PandaUI {

// How a picture is placed in the view (the content modes of a UIImageView): stretched to its
// size, scaled to fit inside it or to cover it with its proportions kept, or as it is at the center.
enum class ImageContentMode {
    ScaleToFill,
    ScaleAspectFit,
    ScaleAspectFill,
    Center,
};

class ImageView : public View {
public:
    ImageView();
    explicit ImageView(TextureHandle image);

    // The picture: a texture of the renderer (the image of a UIImageView).
    void setImage(TextureHandle image);
    TextureHandle getImage() const {
        return m_image;
    }
    // What the picture is multiplied by (the tintColor of UIKit): white leaves it as it is, a
    // token follows the theme — icons are white masks tinted here.
    void setTintColor(ThemeColor color);
    const ThemeColor &getTintColor() const {
        return m_tintColor;
    }
    void setContentMode(ImageContentMode contentMode);
    ImageContentMode getContentMode() const {
        return m_contentMode;
    }
    // Vertical UV flip: render-to-texture (FBO) usually arrives flipped in Y — the scene viewport
    // sets true so that the frame is "right side up".
    void setFlippedVertical(bool flip);
    bool isFlippedVertical() const {
        return m_flipVertical;
    }

    // The size of the picture, in points.
    Size intrinsicContentSize() const override;

protected:
    void draw(Rect bounds) override;

private:
    TextureHandle m_image;
    ThemeColor m_tintColor;
    ImageContentMode m_contentMode;
    bool m_flipVertical = false;
};

} // namespace PandaUI
