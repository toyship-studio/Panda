#pragma once

#include <cstdint>
#include <type_traits>
#include <cstddef>

namespace Bamboo {

#define BAMBOO_INVALID_HANDLE 0

// An entity of the world: its id. A script gets one from the world — a field set in the
// inspector, a search by tag, a collision — and may keep the number and make a handle from it.
#define BAMBOO_HANDLE(name)                                                                                            \
    struct name {                                                                                                      \
        name(uint32_t id)                                                                                              \
            : id(id) {}                                                                                                \
        name()                                                                                                         \
            : id(BAMBOO_INVALID_HANDLE) {}                                                                             \
        uint32_t id;                                                                                                   \
        bool isValid() const {                                                                                         \
            return id != BAMBOO_INVALID_HANDLE;                                                                        \
        }                                                                                                              \
    };

namespace Internal {
    struct HandleAccess;
}

// A reference to something the engine holds: an asset of the project, or a mesh or a texture the
// script created. A script is given one — by a field set in the inspector, by a call of the API —
// and does not make one from a number: a game carries the assets its worlds name (docs/reference/export.md),
// and a number written in code names nothing the cook of the game can see. The id is there to
// tell handles apart, for a log and for a save file; a saved id becomes a handle again by looking
// for it among the handles the script was given (a list field).
#define BAMBOO_RESOURCE_HANDLE(name)                                                                                   \
    struct name {                                                                                                      \
        name() = default;                                                                                              \
        uint32_t id() const {                                                                                          \
            return m_id;                                                                                               \
        }                                                                                                              \
        bool isValid() const {                                                                                         \
            return m_id != BAMBOO_INVALID_HANDLE;                                                                      \
        }                                                                                                              \
        bool operator==(const name &other) const {                                                                     \
            return m_id == other.m_id;                                                                                 \
        }                                                                                                              \
        bool operator!=(const name &other) const {                                                                     \
            return m_id != other.m_id;                                                                                 \
        }                                                                                                              \
                                                                                                                       \
    private:                                                                                                           \
        friend struct Internal::HandleAccess;                                                                          \
        explicit name(uint32_t id)                                                                                     \
            : m_id(id) {}                                                                                              \
        uint32_t m_id = BAMBOO_INVALID_HANDLE;                                                                         \
    };

// A reference to an asset of a kind a module brings — an audio clip of the Audio module: a
// resource handle that names the kind of its assets (the name the kind is registered by), so a
// field of it in a script is a field of that kind in the inspector, a list of them takes a
// folder of such files, and the cook of the game packs what the field names. The module declares
// the handle next to its API: BAMBOO_ASSET_HANDLE(AudioClipHandle, "audio").
#define BAMBOO_ASSET_HANDLE(name, kind)                                                                                \
    struct name {                                                                                                      \
        static constexpr const char *ASSET_KIND = kind;                                                                \
        name() = default;                                                                                              \
        uint32_t id() const {                                                                                          \
            return m_id;                                                                                               \
        }                                                                                                              \
        bool isValid() const {                                                                                         \
            return m_id != BAMBOO_INVALID_HANDLE;                                                                      \
        }                                                                                                              \
        bool operator==(const name &other) const {                                                                     \
            return m_id == other.m_id;                                                                                 \
        }                                                                                                              \
        bool operator!=(const name &other) const {                                                                     \
            return m_id != other.m_id;                                                                                 \
        }                                                                                                              \
                                                                                                                       \
    private:                                                                                                           \
        friend struct Internal::HandleAccess;                                                                          \
        explicit name(uint32_t id)                                                                                     \
            : m_id(id) {}                                                                                              \
        uint32_t m_id = BAMBOO_INVALID_HANDLE;                                                                         \
    };

BAMBOO_HANDLE(EntityHandle);
BAMBOO_RESOURCE_HANDLE(TextureHandle);
BAMBOO_RESOURCE_HANDLE(MaterialHandle);
BAMBOO_RESOURCE_HANDLE(MeshHandle);
BAMBOO_RESOURCE_HANDLE(WorldHandle);
BAMBOO_RESOURCE_HANDLE(FontHandle); // a font asset (.ttf / .otf): Bamboo::UI::font puts it into a PandaUI::Font

namespace Internal {
    // How the SDK itself makes a handle from the id the engine gave it. Not for the code of a game.
    struct HandleAccess {
        template<typename HandleType>
        static HandleType make(uint32_t id) {
            return HandleType(id);
        }
    };
} // namespace Internal

struct Vec2 {
    union {
        float x, width;
    };
    union {
        float y, height;
    };

    Vec2()
        : x(0)
        , y(0) {}

    Vec2(float x, float y)
        : x(x)
        , y(y) {}

    bool operator==(const Vec2 &l) {
        return l.x == x && l.y == y;
    }

    bool operator!=(const Vec2 &l) {
        return !(*this == l);
    }

    static Vec2 zero() {
        return Vec2();
    }
};

struct Vec3 {
    union {
        float x, r, width;
    };
    union {
        float y, g, height;
    };
    union {
        float z, b;
    };

    Vec3()
        : x(0)
        , y(0)
        , z(0) {}

    Vec3(float x, float y, float z)
        : x(x)
        , y(y)
        , z(z) {}
};

struct Vec4 {
    union {
        float x, r, width;
    };
    union {
        float y, g, height;
    };
    union {
        float z, b;
    };
    union {
        float w, a;
    };

    Vec4()
        : x(0)
        , y(0)
        , z(0)
        , w(0) {}

    Vec4(float x, float y, float z, float w)
        : x(x)
        , y(y)
        , z(z)
        , w(w) {}
};

using Size = Vec2;
using Color = Vec4;
using Quat = Vec4;

} // namespace Bamboo
