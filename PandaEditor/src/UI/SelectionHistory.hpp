#pragma once

#include <Panda/Base/UUID.hpp>

#include <functional>
#include <vector>

namespace Editor {

// The selections of entities one after another, of the world in front: Back and Forward select
// again what was selected. Another world, another history.
class SelectionHistory final {
public:
    using Entities = std::vector<Panda::UUID>;

    void record(Entities entities);
    // The selection `step` away (-1 — back, 1 — forward), of the entities that are still there: a
    // selection whose entities are all gone is passed over. Empty — there is none that way.
    Entities move(int step, const std::function<bool(Panda::UUID)> &isAlive);
    void clear();

    bool canGoBack() const {
        return m_current > 0;
    }
    bool canGoForward() const {
        return m_current + 1 < static_cast<int>(m_selections.size());
    }

private:
    std::vector<Entities> m_selections; // each sorted: the order of a selection means nothing
    int m_current = -1;                 // -1 — nothing was selected yet
    Entities m_shown;                   // the current one as `move` gave it, without the entities that are gone
};

} // namespace Editor
