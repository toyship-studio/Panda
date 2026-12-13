#pragma once

#include "Miren/Miren.hpp"

#include <Foundation/Logger.hpp>
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <string_view>

namespace Miren {

// Draw call input: name + value, without a program — the slot is resolved at render time
// by the layout of the submit's program (submit(viewId, program)).
struct PassInput {
    static constexpr size_t MAX_NAME_SIZE = 128;

    std::array<char, MAX_NAME_SIZE> name;
    // What a renderer knows the input by: the name and the type folded into a number when the
    // input is made. A program resolves a name to its slots once and finds them by the key
    // afterwards — a draw has a dozen inputs and a frame thousands of draws, a string lookup per
    // input was most of the time a draw took.
    uint64_t key;
    RenderPassInputType type;
    void *data;
    uint16_t alignment;
    uint16_t size;

    PassInput(std::string_view name, RenderPassInputType type, void *data, uint16_t size)
        : name()
        , key(0)
        , type(type)
        , data(data)
        , alignment(0)
        , size(size) {
        PND_ASSERT(name.size() < MAX_NAME_SIZE, "PASS INPUT NAME IS TOO LONG");
        const size_t copySize = std::min(name.size(), MAX_NAME_SIZE - 1);
        if (copySize > 0) { std::memcpy(this->name.data(), name.data(), copySize); }
        this->name[copySize] = '\0';
        // FNV-1a over the name, then the type: a buffer and a texture of one name are two inputs.
        uint64_t hash = 14695981039346656037ull;
        for (size_t i = 0; i < copySize; i++) {
            hash = (hash ^ static_cast<uint8_t>(name[i])) * 1099511628211ull;
        }
        key = (hash ^ static_cast<uint64_t>(type)) * 1099511628211ull;
    }
};

} // namespace Miren
