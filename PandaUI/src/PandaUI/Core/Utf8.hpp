#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

// UTF-8 as the library reads and writes it: every text of PandaUI is UTF-8 bytes, and an index
// into a text is an index of a byte.
namespace PandaUI::Utf8 {

/// The character that starts at `index` (which is inside the text); `index` moves past it. A byte
/// that starts no whole character reads as '?' and is passed alone, so a text that is not UTF-8
/// still shows its length.
inline uint32_t decode(std::string_view text, size_t &index) {
    const auto *bytes = reinterpret_cast<const unsigned char *>(text.data());
    const unsigned char first = bytes[index++];
    if (first < 0x80) { return first; }

    if ((first >> 5) == 0x6 && index < text.size()) {
        const uint32_t second = bytes[index++] & 0x3F;
        return ((first & 0x1F) << 6) | second;
    }

    if ((first >> 4) == 0xE && index + 1 < text.size()) {
        const uint32_t second = bytes[index++] & 0x3F;
        const uint32_t third = bytes[index++] & 0x3F;
        return ((first & 0x0F) << 12) | (second << 6) | third;
    }

    if ((first >> 3) == 0x1E && index + 2 < text.size()) {
        const uint32_t second = bytes[index++] & 0x3F;
        const uint32_t third = bytes[index++] & 0x3F;
        const uint32_t fourth = bytes[index++] & 0x3F;
        return ((first & 0x07) << 18) | (second << 12) | (third << 6) | fourth;
    }

    return '?';
}

/// Adds a character to the end of a text.
inline void append(std::string &text, uint32_t codepoint) {
    if (codepoint <= 0x7F) {
        text.push_back(static_cast<char>(codepoint));
    } else if (codepoint <= 0x7FF) {
        text.push_back(static_cast<char>(0xC0 | (codepoint >> 6)));
        text.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else if (codepoint <= 0xFFFF) {
        text.push_back(static_cast<char>(0xE0 | (codepoint >> 12)));
        text.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
        text.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else {
        text.push_back(static_cast<char>(0xF0 | (codepoint >> 18)));
        text.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F)));
        text.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
        text.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    }
}

/// The spaces a line never ends at: the no-break space and the narrow one, which a system puts
/// into the time and the date it formats (10:41 AM, 2026 г.). A space in every other way: as wide
/// as the face has it — a face without the character gives it its own space (FontAtlas) —, nothing
/// drawn, and the end of a word.
constexpr uint32_t NO_BREAK_SPACE = 0x00A0;
constexpr uint32_t NARROW_NO_BREAK_SPACE = 0x202F;
constexpr std::array<uint32_t, 2> NO_BREAK_SPACES = {NO_BREAK_SPACE, NARROW_NO_BREAK_SPACE};

inline bool isNoBreakSpace(uint32_t codepoint) {
    return std::find(NO_BREAK_SPACES.begin(), NO_BREAK_SPACES.end(), codepoint) != NO_BREAK_SPACES.end();
}

/// A byte in the middle of a character: no character starts at it.
inline bool isContinuation(char byte) {
    return (static_cast<unsigned char>(byte) & 0xC0) == 0x80;
}

/// Where the character before `index` starts; 0 at the start of the text.
inline size_t previousBoundary(std::string_view text, size_t index) {
    if (index == 0) { return 0; }
    index = std::min(index, text.size()) - 1;
    while (index > 0 && isContinuation(text[index])) {
        --index;
    }
    return index;
}

/// Where the character at `index` ends; the size of the text at its end.
inline size_t nextBoundary(std::string_view text, size_t index) {
    if (index >= text.size()) { return text.size(); }
    ++index;
    while (index < text.size() && isContinuation(text[index])) {
        ++index;
    }
    return index;
}

} // namespace PandaUI::Utf8
