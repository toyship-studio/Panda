#pragma once

#include "PandaUI/Core/Base.hpp"
#include "PandaUI/Core/Style.hpp"
#include "PandaUI/Core/TextureHandle.hpp"
#include "PandaUI/Rendering/DrawList.hpp"
#include "PandaUI/Rendering/Font.hpp"
#include "PandaUI/Rendering/Layer.hpp"
#include "PandaUI/Rendering/PrimBuffer.hpp"

#include <cstdint>
#include <string_view>
#include <vector>

namespace PandaUI {

/// What a view draws itself with (View::draw): rectangles, images, lines and text, each over what
/// was drawn before it, in the view's own coordinates. In the PandaUI core it only assembles the
/// draw list; the actual rendering is done by the backend.
class UIRenderer final {
public:
    // A rectangle with all that can be done to one: turned, put through a transform, filled with
    // a part of a texture. A plain one is a Rect and a Color (drawRect). Everything here is
    // written with the types of the library: a view draws the same way in every language it is
    // written in.
    struct RectData {
        // The middle of the rectangle, in the coordinates of the view that draws it.
        Point center;
        // The part of the texture the rectangle shows; all of it when nothing is said.
        Rect textureCoords = Rect(0.f, 0.f, 1.f, 1.f);
        Size size;
        Color color;
        // Turned about its middle, in degrees.
        float rotation = 0.f;
        // A transform of the rectangle as a whole, in the same coordinates, over its center and
        // rotation: what a view draws turned around a point of its own (the digits of a dial
        // that turns) gives its shapes one. For more than a rectangle — text, a clip, a picture
        // of several shapes — there is UIRenderer::pushTransform.
        AffineTransform transform;
        TextureHandle texture;

        RectData() = default;
        RectData(Rect rect, Color color)
            : center(rect.midX(), rect.midY())
            , size(rect.size)
            , color(color) {}
    };

    // What the frame being drawn has come to so far: asked before and after a view draws, the
    // difference is what that view cost.
    struct Statistics {
        // The commands that are closed; the one still being filled is not among them.
        uint32_t drawCalls = 0;
        // The pieces the shapes came to: one for a rectangle or an image in nine slices, three
        // for a line with its round caps, one for a glyph of a text.
        uint32_t primitiveCount = 0;
        uint32_t vertexCount = 0;
        uint32_t indexCount = 0;
    };

    UIRenderer();
    UIRenderer(UIRenderer &other) = delete;
    ~UIRenderer();
    void begin();
    void drawRect(Rect rect, Color color);
    // Every corner has a radius of its own; a single number is that of all four. One that has no
    // room in the rectangle is made smaller, the others with it.
    void drawRoundedRect(Rect rect, CornerRadii radii, Color color);
    // The line lies inside the rectangle, along its edge.
    void drawRoundedRectBorder(Rect rect, CornerRadii radii, float borderWidth, Color color);
    // What a layer is filled with and casts, for a view that draws the same by itself. The shadow
    // is that of a shape of the rectangle, for the shape to be drawn over it.
    void drawGradient(const LayerGradient &gradient, Rect rect, CornerRadii radii = {});
    void drawShadow(const ShadowStyle &shadow, Rect rect, CornerRadii radii = {});
    // An image stretched over the rectangle (the draw(in:) of a UIImage), its colors multiplied
    // by the tint. The image of a layer is a part of a texture, with caps that keep their size:
    // the resizable image of UIKit.
    void drawImage(TextureHandle image, Rect rect, Color tint = Color::white());
    void drawImage(const LayerImage &resizable, Rect rect);
    // The ends are round: lines that meet in a point — an arrow, a check mark — join smoothly.
    void drawLine(Point from, Point to, float width, Color color);
    void drawTriangle(Point a, Point b, Point c, Color color);
    // A text as a label writes it: in the face of the font, at its size by the text scale of the
    // window (Context::textScale). The position is the top left corner of the first line, '\n'
    // begins the next one; what the text takes is measureText (the draw(at:) and the size of a
    // string in UIKit). A text that wraps, is cut or is aligned is a Label.
    void drawText(std::string_view text, Point position, const Font &font, Color color, float letterSpacing = 0.f);
    Size measureText(std::string_view text, const Font &font, float letterSpacing = 0.f) const;
    // The same shapes of a rectangle that is turned, transformed or filled with a texture.
    void drawRect(const RectData &data);
    void drawRoundedRect(const RectData &data, CornerRadii radii);
    void drawRoundedRectBorder(const RectData &data, CornerRadii radii, float borderWidth);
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
    void pushClipRoundedRect(Rect rect, CornerRadii radii);
    void popClipRect();
    // What is drawn until the matching pop — shapes, text, pictures, and the clips pushed inside
    // — is put through the transform: scaled, turned, moved. A view is drawn inside one that
    // takes its own coordinates to where it is seen (View::draw), and may put a part of its
    // picture into one more. Transforms nest: the one pushed last is applied first.
    void pushTransform(const AffineTransform &transform);
    void popTransform();
    // What is drawn until the matching pop is this much more see-through: the opacity of a view
    // covers its layer, what it draws and its subviews (View::render). Nested opacities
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
    friend class Label;
    friend class TextField;

    // The colors of the four corners of a shape: one color, or a gradient along a side or along
    // a diagonal. A rectangle is two triangles: four colors that are no gradient would meet in a
    // crease.
    struct CornerColors {
        Color topLeft, topRight, bottomRight, bottomLeft;
    };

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
    // The transform in force — every push composed — with what each shape asks of it. Every view
    // that is drawn pushes one, the place of its own coordinates (View::renderBody): a push and a
    // pop cost no more than a copy.
    struct TransformState {
        AffineTransform transform;
        bool isIdentity = true;
        float scale = 1.f; // the smaller of the two scales
    };
    std::vector<TransformState> m_transformStack; // the one before each push
    TransformState m_transform;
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
    // The glyphs of an atlas at a size as it is: what lays its text out by the atlas (a label, a
    // text field) draws every line by the one it measured with. A size of zero is that of the atlas.
    void drawGlyphs(
        const FontAtlas &atlas,
        std::string_view text,
        Point position,
        Color color,
        float fontSize,
        float letterSpacing = 0.f,
        bool italic = false
    );
    // An image in nine slices: the corners keep their size (capInsets, in texture pixels of the
    // image data.textureCoords selects), the edges stretch along one axis, the center along both.
    // capScale is texture pixels per point (2 for an image of double density). Zero insets — one
    // stretched quad. data.texture is the image, data.color its tint.
    void drawNineSlice(const RectData &data, EdgeInsets capInsets, float capScale);

    // A clip of `rect` with these corners, as given: put through the transform in force.
    void pushClip(Rect rect, CornerRadii radii);
    void applyClipState();
    static void writeMask(DrawCommand::Mask &mask, Rect rect, CornerRadii radii, const AffineTransform &toLocal);
    // With `colors` the shape is a gradient, its own color not used. One radius for every corner
    // takes the analytic path, differing ones are tessellated.
    void drawRect(const glm::mat4 &transform, RectData rect, const CornerColors *colors);
    void drawRoundedRect(const glm::mat4 &transform, RectData rect, CornerRadii radii, const CornerColors *colors);
    void drawRoundedRectBorder(const glm::mat4 &transform, RectData rect, CornerRadii radii, float borderWidth);
    // A single quad with SDF parameters (RoundedSDF): an analytic rounded rectangle.
    // borderWidth == 0 — fill; > 0 — stroke (inward from the edge); < 0 — a shadow, its soft edge
    // that wide (outward from the edge). No texture; the color is rect.color, or the four corner
    // colors of a gradient.
    void emitRoundedSDF(
        const glm::mat4 &transform, const RectData &rect, float cornerRadius, float borderWidth,
        const CornerColors *colors
    );
};

} // namespace PandaUI
