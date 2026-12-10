#include "Panda/Renderer/SceneSeason.hpp"

#include "Panda/Assets/MaterialSystemValues.hpp"

#include <cmath>

namespace Panda {

namespace {

    float s_yearPhase = SceneSeason::SUMMER;

} // namespace

void SceneSeason::apply(float yearPhase) {
    s_yearPhase = yearPhase - std::floor(yearPhase);
    // set dedups by value: apply may be called every frame.
    MaterialSystemValues::set("seasonPhase", s_yearPhase, "Set by the season of the world", "seasonComponent");
}

float SceneSeason::yearPhase() {
    return s_yearPhase;
}

} // namespace Panda
