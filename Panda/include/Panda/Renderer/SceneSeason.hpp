#pragma once

namespace Panda {

// The season of a frame: where in its year the world drawn is — the main SeasonComponent of that
// world (WorldView::render), summer in a world without one. An application without a world
// applies its own. The year is a phase in 0..1: 0 — spring begins, 0.25 — summer, 0.5 — autumn,
// 0.75 — winter. apply() publishes it as the system material field seasonPhase — the engine sets
// the field of that name in every material (MaterialSystemValues), and the foliage that has
// seasons opens, turns and drops its leaves by it (panda/season.hlsli).
class SceneSeason final {
public:
    static constexpr float SPRING = 0.f;
    static constexpr float SUMMER = 0.25f;
    static constexpr float AUTUMN = 0.5f;
    static constexpr float WINTER = 0.75f;

    // Any number: the phase wraps into 0..1.
    static void apply(float yearPhase);
    // The phase as applied; SUMMER until the first apply.
    static float yearPhase();
};

} // namespace Panda
