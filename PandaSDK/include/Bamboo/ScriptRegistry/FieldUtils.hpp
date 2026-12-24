#pragma once

// What the registration of script classes and of their fields is written with (Bamboo.hpp,
// ScriptRegistry.hpp): the type of a field without its pointers and qualifiers, the offset of a
// field in its class, a comparison of names. Not a part of the API of a game.

#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace Bamboo {

template<typename T>
struct RemoveAllPointersHelper {
    using Type = T;
};

template<typename T>
struct RemoveAllPointersHelper<T *> {
    using Type = typename RemoveAllPointersHelper<T>::Type;
};

template<typename T>
using RemoveAllPointers = typename RemoveAllPointersHelper<T>::Type;

template<typename T>
struct StripTypeHelper {
    using Type = std::remove_cvref_t<RemoveAllPointers<std::remove_reference_t<std::remove_all_extents_t<T>>>>;
};

template<typename T>
using StripType = typename StripTypeHelper<T>::Type;

template<typename T>
concept hasFields = requires(T) { StripType<T>::getFields(); };

template<typename T, typename U>
constexpr std::size_t offsetOf(U T::*member) {
    return reinterpret_cast<std::size_t>(&(reinterpret_cast<T const volatile *>(0)->*member));
}

inline void *addOffset(void *data, size_t offset) {
    return static_cast<uint8_t *>(data) + offset;
}

inline int32_t strCmp(const char *lhs, const char *rhs, int32_t max = 100) {
    for (; max > 0 && *lhs == *rhs; ++lhs, ++rhs, --max) {
        if (*lhs == '\0' || *rhs == '\0') { break; }
    }

    if (0 == max) { return 0; }

    return *lhs - *rhs;
}

} // namespace Bamboo
