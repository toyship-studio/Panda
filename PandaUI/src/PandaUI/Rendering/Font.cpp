#include "PandaUI/Rendering/Font.hpp"

#include "PandaUI/Core/Utf8.hpp"

#define STB_TRUETYPE_IMPLEMENTATION
#include <stb_truetype.h>

#include <algorithm>
#include <array>
#include <memory>
#include <utility>
#include <vector>

namespace PandaUI {

namespace {

    // The ranges of characters an atlas holds of its face: Latin, Cyrillic, and the "General
    // Punctuation" of U+2010..U+2027 — dashes – —, quotes ‘ ’ “ ”, ellipsis …, bullet •.
    struct CharacterRange {
        int first;
        int last;
    };
    constexpr std::array<CharacterRange, 3> CHARACTER_RANGES = {{{0x0020, 0x00FF}, {0x0400, 0x052F}, {0x2010, 0x2027}}};
    // The UI symbols outside those ranges: the arrows and key glyphs of hints and hotkeys, the minus
    // of a number, a few shapes, the marks of active items (✓ in the theme cards). Inter has them
    // all, JetBrains Mono all but the stars; a face that lacks one falls back to the bundled font
    // (the glyph is not stored for it).
    constexpr std::array<int, 18> UI_SYMBOLS = {
        0x2190, 0x2191, 0x2192, 0x2193, // ← ↑ → ↓
        0x21E7, 0x2303, 0x2318, 0x2325, // ⇧ ⌃ ⌘ ⌥
        0x232B, 0x23CE,                 // ⌫ ⏎
        0x2212,                         // − (a minus, not a hyphen)
        0x25A0, 0x25B6, 0x25CF,         // ■ ▶ ●
        0x2605, 0x2606,                 // ★ ☆
        0x2713, 0x2717,                 // ✓ ✗
    };

    // The pictures an atlas may be, the smallest first.
    struct AtlasSize {
        int width;
        int height;
    };
    constexpr std::array<AtlasSize, 5> ATLAS_SIZES = {
        {{512, 512}, {1024, 512}, {1024, 1024}, {2048, 1024}, {2048, 2048}}
    };

    // The larger pages (FontAtlas::setSource): how much a glyph may be stretched before a text takes
    // the next size, the largest size there is, the characters of a page.
    constexpr float MOST_STRETCH = 1.25f;
    constexpr float LARGEST_PAGE = 160.f;
    constexpr uint32_t PAGE_CHARACTERS = 128;

    // What the face has of `characters`, drawn at `pixelSize` into the smallest picture it fits into.
    // A character the face does not have is left out: resolveGlyph goes down the fallback chain for
    // it instead of drawing the box a face has for what it lacks.
    FontAtlas::CpuAtlas rasterize(const stbtt_fontinfo &face, float pixelSize, std::vector<int> characters) {
        FontAtlas::CpuAtlas cpu;
        std::erase_if(characters, [&face](int character) { return stbtt_FindGlyphIndex(&face, character) == 0; });
        if (characters.empty()) { return cpu; }
        const int count = static_cast<int>(characters.size());
        std::vector<stbtt_packedchar> packed(characters.size());
        stbtt_pack_range range{};
        range.font_size = pixelSize;
        range.array_of_unicode_codepoints = characters.data();
        range.num_chars = count;
        range.chardata_for_range = packed.data();

        // The places are found first, and only a picture that holds every glyph is drawn.
        std::vector<stbrp_rect> places(characters.size());
        std::vector<unsigned char> alpha;
        for (const AtlasSize size : ATLAS_SIZES) {
            alpha.assign(static_cast<size_t>(size.width) * size.height, 0);
            stbtt_pack_context context;
            if (!stbtt_PackBegin(&context, alpha.data(), size.width, size.height, 0, 1, nullptr)) { return cpu; }
            stbtt_PackSetOversampling(&context, 1, 1);
            stbtt_PackFontRangesGatherRects(&context, &face, &range, 1, places.data());
            stbtt_PackFontRangesPackRects(&context, places.data(), count);
            const bool fits =
                std::all_of(places.begin(), places.end(), [](const stbrp_rect &place) { return place.was_packed; });
            const bool drawn =
                fits && stbtt_PackFontRangesRenderIntoRects(&context, &face, &range, 1, places.data()) != 0;
            stbtt_PackEnd(&context);
            if (!drawn) { continue; }
            cpu.width = size.width;
            cpu.height = size.height;
            break;
        }
        if (cpu.width == 0) { return cpu; }

        for (int i = 0; i < count; ++i) {
            stbtt_aligned_quad quad;
            float unusedX = 0.f;
            float unusedY = 0.f;
            stbtt_GetPackedQuad(packed.data(), cpu.width, cpu.height, i, &unusedX, &unusedY, &quad, 0);
            FontAtlas::Glyph &glyph = cpu.glyphs[static_cast<uint32_t>(characters[static_cast<size_t>(i)])];
            glyph.x0 = quad.x0;
            glyph.y0 = quad.y0;
            glyph.x1 = quad.x1;
            glyph.y1 = quad.y1;
            glyph.u0 = quad.s0;
            glyph.v0 = quad.t0;
            glyph.u1 = quad.s1;
            glyph.v1 = quad.t1;
            glyph.advanceX = packed[static_cast<size_t>(i)].xadvance;
        }

        cpu.rgbaPixels.assign(alpha.size() * 4, 255);
        for (size_t i = 0; i < alpha.size(); ++i) { cpu.rgbaPixels[i * 4 + 3] = alpha[i]; }
        cpu.rgbaPixels[3] = 255; // the corner is white: what is filled with a color is drawn with it
        cpu.whiteTextureCoords.origin =
            Point(0.5f / static_cast<float>(cpu.width), 0.5f / static_cast<float>(cpu.height));
        cpu.whiteTextureCoords.size = Size(0.f, 0.f);

        int ascent = 0;
        int descent = 0;
        int lineGap = 0;
        const float scale = stbtt_ScaleForPixelHeight(&face, pixelSize);
        stbtt_GetFontVMetrics(&face, &ascent, &descent, &lineGap);
        cpu.pixelSize = pixelSize;
        cpu.ascent = static_cast<float>(ascent) * scale;
        cpu.descent = static_cast<float>(descent) * scale;
        cpu.lineHeight = static_cast<float>(ascent - descent + lineGap) * scale;
        cpu.valid = true;
        return cpu;
    }

    bool openFace(stbtt_fontinfo &face, const void *data, int faceIndex) {
        const auto *bytes = static_cast<const unsigned char *>(data);
        const int offset = stbtt_GetFontOffsetForIndex(bytes, faceIndex);
        return offset >= 0 && stbtt_InitFont(&face, bytes, offset) != 0;
    }

} // namespace

std::shared_ptr<FontAtlas> FontAtlas::createFromMemory(
    const void *data, uint32_t size, float pixelSize, CreateAtlasTextureFn createTexture, void *userData, int faceIndex
) {
    return createFromCpuAtlas(rasterizeFromMemory(data, size, pixelSize, faceIndex), createTexture, userData);
}

std::shared_ptr<FontAtlas>
FontAtlas::createFromCpuAtlas(CpuAtlas &&cpu, CreateAtlasTextureFn createTexture, void *userData) {
    if (!cpu.valid || !createTexture) { return nullptr; }
    auto font = std::make_shared<FontAtlas>();
    font->m_pixelSize = cpu.pixelSize;
    font->m_ascent = cpu.ascent;
    font->m_descent = cpu.descent;
    font->m_lineHeight = cpu.lineHeight;
    font->m_glyphs = std::move(cpu.glyphs);
    font->m_whiteTextureCoords = cpu.whiteTextureCoords;

    AtlasData atlas;
    atlas.rgbaPixels = cpu.rgbaPixels.data();
    atlas.width = static_cast<uint16_t>(cpu.width);
    atlas.height = static_cast<uint16_t>(cpu.height);
    font->m_texture = createTexture(userData, atlas);
    if (!font->m_texture.isValid()) { return nullptr; }
    return font;
}

FontAtlas::CpuAtlas FontAtlas::rasterizeFromMemory(const void *data, uint32_t size, float pixelSize, int faceIndex) {
    stbtt_fontinfo face;
    if (!data || size == 0 || !openFace(face, data, faceIndex)) { return {}; }

    std::vector<int> characters(UI_SYMBOLS.begin(), UI_SYMBOLS.end());
    characters.push_back(static_cast<int>(Utf8::NARROW_NO_BREAK_SPACE)); // the advance the face has for it
    for (const CharacterRange &range : CHARACTER_RANGES) {
        for (int character = range.first; character <= range.last; ++character) { characters.push_back(character); }
    }
    // pixelSize is noticeably larger than the logical point size so that text stays sharp when enlarged
    // (headings, retina 2x — the geometry is in physical pixels). drawText normalizes a glyph through
    // scale = fontSize / pixelSize.
    CpuAtlas cpu = rasterize(face, pixelSize, std::move(characters));

    // A no-break space the face has no glyph for is the space of the face: its own gap and nothing
    // drawn. Not the glyph of another face — a monospaced one keeps its columns (JetBrains Mono has
    // no U+202F) — and not '?'. What measures a text and what draws it read this one entry.
    if (const auto space = cpu.glyphs.find(' '); space != cpu.glyphs.end()) {
        const Glyph glyph = space->second;
        for (const uint32_t codepoint : Utf8::NO_BREAK_SPACES) { cpu.glyphs.try_emplace(codepoint, glyph); }
    }
    return cpu;
}

void FontAtlas::setSource(LoadFontFn load, CreateAtlasTextureFn createTexture, void *userData, int faceIndex) {
    m_source = {std::move(load), createTexture, userData, faceIndex};
    m_pages.clear();
}

std::shared_ptr<FontAtlas> FontAtlas::makePage(float pixelSize, uint32_t firstCodepoint) const {
    const FontBytes bytes = m_source.load();
    stbtt_fontinfo face;
    if (!bytes || bytes->empty() || !openFace(face, bytes->data(), m_source.faceIndex)) { return nullptr; }
    std::vector<int> characters;
    for (uint32_t codepoint = firstCodepoint; codepoint < firstCodepoint + PAGE_CHARACTERS; ++codepoint) {
        if (m_glyphs.contains(codepoint)) { characters.push_back(static_cast<int>(codepoint)); }
    }
    return createFromCpuAtlas(
        rasterize(face, pixelSize, std::move(characters)), m_source.createTexture, m_source.userData
    );
}

FontAtlas::GlyphRef FontAtlas::glyphOfLargerPage(uint32_t codepoint, float drawnSize) const {
    float size = m_pixelSize;
    while (drawnSize > size * MOST_STRETCH && size * 2.f <= LARGEST_PAGE) { size *= 2.f; }
    if (size == m_pixelSize || !m_source.load) { return {}; }
    const uint32_t first = codepoint - codepoint % PAGE_CHARACTERS;
    auto page = m_pages.find({size, first});
    if (page == m_pages.end()) { page = m_pages.emplace(std::pair(size, first), makePage(size, first)).first; }
    if (!page->second) { return {}; }
    const auto glyph = page->second->m_glyphs.find(codepoint);
    return glyph != page->second->m_glyphs.end() ? GlyphRef{&glyph->second, page->second.get()} : GlyphRef{};
}

std::vector<TextureHandle> FontAtlas::textures() const {
    std::vector<TextureHandle> textures{m_texture};
    for (const auto &[place, page] : m_pages) {
        if (page) { textures.push_back(page->m_texture); }
    }
    return textures;
}

const FontAtlas::Glyph *FontAtlas::findGlyph(uint32_t codepoint) const {
    auto it = m_glyphs.find(codepoint);
    if (it != m_glyphs.end()) { return &it->second; }

    it = m_glyphs.find(m_fallbackCodepoint);
    if (it != m_glyphs.end()) { return &it->second; }

    return nullptr;
}

FontAtlas::GlyphRef FontAtlas::resolveGlyph(uint32_t codepoint) const {
    const FontAtlas *atlas = this;
    for (int depth = 0; atlas && depth < 8; ++depth) {
        const auto it = atlas->m_glyphs.find(codepoint);
        if (it != atlas->m_glyphs.end()) { return {&it->second, atlas}; }
        atlas = atlas->m_fallback.get();
    }
    const Glyph *own = findGlyph(codepoint); // nobody has it: this face's '?'
    return {own, own ? this : nullptr};
}

FontAtlas::GlyphRef FontAtlas::resolveGlyph(uint32_t codepoint, float drawnSize) const {
    const GlyphRef own = resolveGlyph(codepoint);
    if (!own.atlas || drawnSize <= own.atlas->m_pixelSize * MOST_STRETCH) { return own; }
    const GlyphRef larger = own.atlas->glyphOfLargerPage(codepoint, drawnSize);
    return larger.glyph ? larger : own;
}

float FontAtlas::advance(uint32_t codepoint, float fontSize) const {
    const GlyphRef ref = resolveGlyph(codepoint);
    if (!ref.glyph || ref.atlas->m_pixelSize <= 0.f) { return 0.f; }
    return ref.glyph->advanceX * (fontSize / ref.atlas->m_pixelSize);
}

Size FontAtlas::measureText(std::string_view text, float fontSize, float letterSpacing) const {
    if (fontSize <= 0.f) { fontSize = m_pixelSize; }
    const float scale = fontSize / m_pixelSize;
    float lineWidth = 0.f;
    float maxWidth = 0.f;
    int lines = 1;

    for (size_t i = 0; i < text.size();) {
        const uint32_t codepoint = Utf8::decode(text, i);
        if (codepoint == '\n') {
            maxWidth = std::max(maxWidth, lineWidth);
            lineWidth = 0.f;
            ++lines;
            continue;
        }
        lineWidth += advance(codepoint, fontSize) + letterSpacing;
    }

    maxWidth = std::max(maxWidth, lineWidth);
    return {maxWidth, m_lineHeight * scale * static_cast<float>(lines)};
}

} // namespace PandaUI
