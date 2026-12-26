#pragma once

#include "PandaUI/Core/Base.hpp"
#include "PandaUI/Core/TextureHandle.hpp"
#include "PandaUI/Rendering/TextLayout.hpp" // FontFamily, FontWeight

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace PandaUI {

// Rasterized font RESOURCE: a glyph atlas of a single face (family × weight) at a reference
// pixelSize; at draw time it is scaled to the required point size and reused for all sizes. Text
// much larger than that takes larger pages of the face, when the atlas knows its font (setSource).
// It is registered in Context (setFontAtlas) and resolved by descriptor. What a widget is given is
// the lightweight value descriptor Font (below), not this resource.
class FontAtlas final {
public:
    struct AtlasData {
        const unsigned char *rgbaPixels = nullptr;
        uint16_t width = 0;
        uint16_t height = 0;
    };

    using CreateAtlasTextureFn = TextureHandle (*)(void *userData, const AtlasData &atlas);

    struct Glyph {
        float x0 = 0.f;
        float y0 = 0.f;
        float x1 = 0.f;
        float y1 = 0.f;
        float u0 = 0.f;
        float v0 = 0.f;
        float u1 = 0.f;
        float v1 = 0.f;
        float advanceX = 0.f;
    };

    // CPU-rasterized atlas: everything that is computed WITHOUT the GPU (can run on a worker thread). The
    // GPU texture is created separately on the main thread (createFromCpuAtlas) — Miren is single-threaded.
    struct CpuAtlas {
        std::vector<unsigned char> rgbaPixels;
        std::unordered_map<uint32_t, Glyph> glyphs;
        Rect whiteTextureCoords;
        int width = 0;
        int height = 0;
        float pixelSize = 0.f;
        float ascent = 0.f;
        float descent = 0.f;
        float lineHeight = 0.f;
        bool valid = false;
    };

    // faceIndex: the face inside a collection (.ttc); 0 for a plain .ttf / .otf.
    static std::shared_ptr<FontAtlas> createFromMemory(
        const void *data, uint32_t size, float pixelSize, CreateAtlasTextureFn createTexture, void *userData,
        int faceIndex = 0
    );

    // Two-phase build for parallel loading: rasterizeFromMemory — pure CPU (thread-safe, no GPU),
    // createFromCpuAtlas — texture upload on the main thread. createFromMemory = the two glued together.
    // The atlas holds what the face has of Latin, Cyrillic, the punctuation of U+2010–U+2027, the UI
    // symbols and the narrow no-break space (U+202F). A no-break space the face has no glyph for is
    // stored as the space of the face: it never comes from another face, and is never a '?'.
    static CpuAtlas rasterizeFromMemory(const void *data, uint32_t size, float pixelSize, int faceIndex = 0);
    static std::shared_ptr<FontAtlas>
    createFromCpuAtlas(CpuAtlas &&cpu, CreateAtlasTextureFn createTexture, void *userData);

    // Where the font of the atlas is read again: `load` gives its bytes. Text drawn larger than the
    // glyphs of the atlas then takes them from pages of the same face twice, four, eight times as
    // large — 128 characters a page, made when a text of that size first needs one —, and a title is
    // as sharp as a label. Without a source large text is the glyphs of the atlas stretched. The
    // layout knows nothing of it: a text takes the same place either way.
    using FontBytes = std::shared_ptr<const std::vector<unsigned char>>;
    using LoadFontFn = std::function<FontBytes()>;
    void setSource(LoadFontFn load, CreateAtlasTextureFn createTexture, void *userData, int faceIndex = 0);

    // The glyph of this face alone; a missing character is the face's '?'.
    const Glyph *findGlyph(uint32_t codepoint) const;
    // A glyph and the atlas that holds it: this face, or the fallback chain when the face lacks the
    // character (a decorative font without Cyrillic, a system font without ✓ or …). The renderer
    // binds that atlas and scales the glyph by ITS pixel size.
    struct GlyphRef {
        const Glyph *glyph = nullptr;
        const FontAtlas *atlas = nullptr;
    };
    GlyphRef resolveGlyph(uint32_t codepoint) const;
    // The same for a text that takes `drawnSize` pixels of the screen: the glyph of a larger page
    // when the one of the atlas would have to be stretched.
    GlyphRef resolveGlyph(uint32_t codepoint, float drawnSize) const;
    // The advance of a codepoint at fontSize, through the fallback chain.
    float advance(uint32_t codepoint, float fontSize) const;
    // The face whose glyphs stand in for the missing ones (the bundled UI font); it may have its own.
    void setFallback(std::shared_ptr<FontAtlas> fallback) {
        m_fallback = std::move(fallback);
    }
    const std::shared_ptr<FontAtlas> &fallback() const {
        return m_fallback;
    }
    // What a text takes at fontSize — that of the atlas when it is zero —, every character wider
    // by the letter spacing.
    Size measureText(std::string_view text, float fontSize = 0.f, float letterSpacing = 0.f) const;

    TextureHandle getTexture() const {
        return m_texture;
    }
    // The textures of the atlas and of its larger pages, for who made them (CreateAtlasTextureFn) to
    // free when the font goes: the atlas does not, it knows no renderer.
    std::vector<TextureHandle> textures() const;

    Rect getWhiteTextureCoords() const {
        return m_whiteTextureCoords;
    }

    float getPixelSize() const {
        return m_pixelSize;
    }

    float getAscent() const {
        return m_ascent;
    }

    float getLineHeight() const {
        return m_lineHeight;
    }

private:
    GlyphRef glyphOfLargerPage(uint32_t codepoint, float drawnSize) const;
    std::shared_ptr<FontAtlas> makePage(float pixelSize, uint32_t firstCodepoint) const;

    TextureHandle m_texture;
    Rect m_whiteTextureCoords;
    std::unordered_map<uint32_t, Glyph> m_glyphs;
    float m_pixelSize = 0.f;
    float m_ascent = 0.f;
    float m_descent = 0.f;
    float m_lineHeight = 0.f;
    uint32_t m_fallbackCodepoint = '?';
    std::shared_ptr<FontAtlas> m_fallback;

    struct Source {
        LoadFontFn load;
        CreateAtlasTextureFn createTexture = nullptr;
        void *userData = nullptr;
        int faceIndex = 0;
    };
    Source m_source;
    // The larger pages by their size and their first character; an empty one could not be made.
    mutable std::map<std::pair<float, uint32_t>, std::shared_ptr<FontAtlas>> m_pages;
};

// Lightweight font value DESCRIPTOR (like UIFont): family + weight + point size. This is what a widget
// receives through setFont(Font). The atlas itself (FontAtlas) is resolved from Context at draw time by
// (family, weight); size is applied as a scale. Tracking/line spacing are NOT part of the font (they are
// paragraph attributes and live as separate Label properties, like NSParagraphStyle in UIKit).
struct Font {
    FontFamily family = FontFamily::Sans;
    FontWeight weight = FontWeight::Regular;
    float size = 16.f;
    // Synthetic italic: the font set has no italic faces, the slant is produced by glyph rendering
    // (a skew from the baseline). The atlas is resolved by the same (family, weight).
    bool italic = false;

    Font() = default;
    constexpr Font(float pointSize, FontWeight fontWeight = FontWeight::Regular, FontFamily fontFamily = FontFamily::Sans)
        : family(fontFamily)
        , weight(fontWeight)
        , size(pointSize) {}

    constexpr Font withSize(float newSize) const {
        Font copy = *this;
        copy.size = newSize;
        return copy;
    }
    constexpr Font withWeight(FontWeight newWeight) const {
        Font copy = *this;
        copy.weight = newWeight;
        return copy;
    }
    constexpr Font withFamily(FontFamily newFamily) const {
        Font copy = *this;
        copy.family = newFamily;
        return copy;
    }
    constexpr Font withItalic(bool newItalic = true) const {
        Font copy = *this;
        copy.italic = newItalic;
        return copy;
    }
    // The fonts of the interface by their size, as UIFont names them: the sans face in a weight,
    // its bold, its slanted one, and the monospaced face.
    static constexpr Font systemFont(float pointSize, FontWeight fontWeight = FontWeight::Regular) {
        return Font(pointSize, fontWeight, FontFamily::Sans);
    }
    static constexpr Font boldSystemFont(float pointSize) {
        return Font(pointSize, FontWeight::Bold, FontFamily::Sans);
    }
    static constexpr Font italicSystemFont(float pointSize) {
        return Font(pointSize, FontWeight::Regular, FontFamily::Sans).withItalic();
    }
    static constexpr Font monospacedSystemFont(float pointSize, FontWeight fontWeight = FontWeight::Regular) {
        return Font(pointSize, fontWeight, FontFamily::Mono);
    }
};

} // namespace PandaUI
