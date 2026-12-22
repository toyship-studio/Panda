#pragma once

#include "PandaUI/Core/Base.hpp"
#include "PandaUI/Rendering/DrawList.hpp"
#include "PandaUI/Rendering/Font.hpp"
#include "PandaUI/Rendering/PrimBuffer.hpp"
#include "PandaUI/Core/TextureHandle.hpp"

#include <cstdint>
#include <string_view>
#include <vector>

namespace PandaUI {

/// UIRenderer is responsible for drawing primitive two-dimensional shapes.
/// In the PandaUI core it only assembles the draw list; the actual rendering is done by the backend.
class UIRenderer final {
public:
    struct RectData {
        RectData()
            : center()
            , textureCoords(0, 0, 1, 1)
            , size()
            , color()
            , rotation(0)
            , transform(1.f)
            , texture() {}

        glm::vec3 center;
        Rect textureCoords;
        Size size;
        Color color;
        float rotation;
        // A transform of the rectangle as a whole, in the points of the window, over its center
        // and rotation: what a view draws turned around a point of its own (the digits of a dial
        // that turns) gives its shapes one. For more than a rectangle — text, a clip, a picture
        // of several shapes — there is UIRenderer::pushTransform.
        glm::mat4 transform;
        TextureHandle texture;
    };

    struct ShadowData {
        Color color = Color(0.f, 0.f, 0.f, 0.f);
        Point offset;
        float radius = 0.f;
        float spread = 0.f;
    };

    // The colors of the four corners of a shape: a linear gradient is two of them repeated.
    struct CornerColors {
        Color topLeft, topRight, bottomRight, bottomLeft;

        static CornerColors uniform(Color color) {
            return {color, color, color, color};
        }
    };

    struct Statistics {
        uint32_t drawCalls = 0;
        uint32_t primitiveCount = 0;
        uint32_t vertexCount = 0;
        uint32_t indexCount = 0;

        uint32_t getTotalVertexCount() const {
            return vertexCount;
        }
        uint32_t getTotalIndexCount() const {
            return indexCount;
        }
    };

    UIRenderer();
    UIRenderer(UIRenderer &other) = delete;
    ~UIRenderer();
    void begin();
    void drawRect(const RectData &rect);
    // Rectangle with bilinear color interpolation across its 4 corners (for palettes/gradients).
    void drawGradientRect(Rect rect, Color topLeft, Color topRight, Color bottomRight, Color bottomLeft);
    // Filled triangle through three points (for disclosure arrows, indicators).
    void drawTriangle(Point a, Point b, Point c, Color color);
    // Line with round caps (thickness in pixels). Round caps give smooth joints at the
    // corners of a polyline — "chevrons"/arrows and other line icons are assembled from it.
    void drawLine(Point a, Point b, float thickness, Color color);
    void drawRoundedRect(const RectData &rect, float cornerRadius);
    void drawRoundedRectBorder(const RectData &rect, float cornerRadius, float borderWidth);
    void drawShadow(const RectData &rect, float cornerRadius, ShadowData shadow);
    // Per-corner radii: a uniform value takes the analytic SDF path, differing ones are tessellated.
    // The gradient variant interpolates the corner colors across the shape (exact for vertical and
    // horizontal gradients, bilinear in between); rect.color is ignored then.
    void drawRoundedRect(const RectData &rect, CornerRadii radii);
    void drawRoundedRect(const RectData &rect, CornerRadii radii, const CornerColors &colors);
    void drawRoundedRectBorder(const RectData &rect, CornerRadii radii, float borderWidth);
    void drawShadow(const RectData &rect, CornerRadii radii, ShadowData shadow);
    // An image in nine slices: the corners keep their size (capInsets, in texture pixels of the
    // image rect.textureCoords selects), the edges stretch along one axis, the center along both.
    // capScale is texture pixels per point (2 for a @2x image). Zero insets — one stretched quad.
    // rect.texture is the image, rect.color its tint.
    void drawNineSlice(const RectData &rect, EdgeInsets capInsets, float capScale = 1.f);
    void drawText(
        const FontAtlas &font, std::string_view text, Point position, Color color, float fontSize = 0.f,
        float letterSpacing = 0.f, bool italic = false
    );
    // Draws a list that was made before, moved by `offset` — the picture of views that are no
    // longer there (a view on its way out is drawn from what it looked like). It is cut by the
    // clips in force, made see-through by the opacity in force and put through the transform in
    // force, like anything drawn now.
    void drawList(const DrawList &list, Point offset);
    void end();
    // What is drawn until the matching pop stays inside the rectangle, and inside every clip
    // pushed before it. Under a transform the rectangle is transformed like what is drawn in it.
    void pushClipRect(Rect rect);
    // A clip with rounded corners: the scissor of the rect plus a mask the shaders apply
    // (DrawCommand::mask). The radii may differ per corner. A command carries one mask — of the
    // innermost clip that needs one, a rounded clip or any clip under a rotation; the clips above
    // it cut by their bounds along the axes.
    void pushClipRoundedRect(Rect rect, float cornerRadius);
    void pushClipRoundedRect(Rect rect, CornerRadii radii);
    void popClipRect();
    // What is drawn until the matching pop — shapes, text, pictures, and the clips pushed inside
    // — is put through the transform: scaled, turned, moved, in the points of the window. A view
    // that is scaled or turned is drawn inside one (View::setScale, View::setRotation), and a
    // view that draws by itself may put a part of its picture into one. Transforms nest: the one
    // pushed last is applied first.
    void pushTransform(const AffineTransform &transform);
    void popTransform();
    // What is drawn until the matching pop is this much more see-through: the opacity of a view
    // covers its surface, what it draws and its subviews (View::render). Nested opacities
    // multiply. The alpha of every primitive is scaled — shapes that overlap inside the view show
    // through each other, the view is not composited as one picture.
    void pushOpacity(float opacity);
    void popOpacity();
    Statistics getStats();
    void setViewportSize(Size viewportSize, Size dpiScale = Size(1.f, 1.f));
    void setViewProj(glm::mat4 viewProj);
    const DrawList &getDrawList() const {
        return m_drawList;
    }
    UIRenderer &operator=(UIRenderer &other) = delete;

private:
    glm::mat4 m_viewProj;
    DrawList m_drawList;
    Statistics m_stats;
    TextureHandle m_currentTexture;
    DrawPrimitive m_currentPrimitive;
    uint32_t m_currentCommandIndexOffset;
    uint32_t m_currentCommandIndexCount;
    bool m_currentCommandHasClip;
    Rect m_currentCommandClipRect;
    Size m_viewportSize;
    Size m_dpiScale;
    // The clip in force: the scissor, in the points of the window, and the mask — in points of
    // its own, which `maskToLocal` takes those of the window to.
    struct ClipState {
        Rect rect;
        bool hasMask = false;
        Rect maskRect;
        CornerRadii maskRadii;
        AffineTransform maskToLocal;
    };
    std::vector<ClipState> m_clipStack;
    std::vector<float> m_opacityStack; // the opacity before each push
    float m_currentOpacity;
    std::vector<AffineTransform> m_transformStack; // the transform before each push
    AffineTransform m_transform;                   // the one in force: every push composed
    bool m_hasTransform;
    float m_transformScale; // the smaller scale of the transform in force
    ClipState m_currentClip;
    bool m_hasCurrentClip;
    bool m_currentClipIsEmpty;
    bool m_currentCommandHasMask;
    Rect m_currentCommandMaskRect;
    CornerRadii m_currentCommandMaskRadii;
    AffineTransform m_currentCommandMaskToLocal;
    TextureHandle m_solidTexture;
    Rect m_solidTextureCoords;

    void reset();
    void flush();
    void updateSolidTexture();
    void syncCurrentBatchState(TextureHandle texture, DrawPrimitive primitive);

    // Opens a primitive in the current batch: checks the clip, synchronizes the state
    // (texture/clip/kind), updates the statistics. Invalid if everything is clipped away.
    PrimBuffer beginPrimitive(TextureHandle texture, DrawPrimitive primitive = DrawPrimitive::Textured);
    // One more primitive in an already open batch — without re-synchronization (for
    // hot loops such as text glyphs, where the texture and clip are known not to change).
    PrimBuffer continuePrimitive();
    // If the rectangle has no texture of its own — substitutes the solid pixel for the fill.
    void resolveSolidTexture(RectData &rect) const;
    // Filled circle as a fan (segments<=0 — pick by the radius). For round line caps.
    void fillCircle(Point center, float radius, Color color, int segments);

    // A clip of `rect` with these corners, as given: put through the transform in force.
    void pushClip(Rect rect, CornerRadii radii);
    void applyClipState();
    static void writeMask(DrawCommand::Mask &mask, Rect rect, CornerRadii radii, const AffineTransform &toLocal);
    void drawRect(const glm::mat4 &transform, RectData rect);
    void drawRoundedRect(const glm::mat4 &transform, RectData rect, CornerRadii radii, const CornerColors *colors);
    void drawRoundedRectBorder(const glm::mat4 &transform, RectData rect, CornerRadii radii, float borderWidth);
    // A single quad with SDF parameters (RoundedSDF): an analytic rounded rectangle.
    // borderWidth == 0 — fill; > 0 — stroke (inward from the edge). No texture; the color is
    // rect.color, or the four corner colors of a gradient.
    void emitRoundedSDF(
        const glm::mat4 &transform, const RectData &rect, float cornerRadius, float borderWidth,
        const CornerColors *colors
    );
};

} // namespace PandaUI
