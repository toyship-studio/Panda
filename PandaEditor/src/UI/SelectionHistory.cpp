#include "UI/SelectionHistory.hpp"

#include <algorithm>

namespace Editor {

namespace {

    constexpr size_t MAX_SELECTIONS = 50;

} // namespace

void SelectionHistory::record(Entities entities) {
    std::sort(entities.begin(), entities.end());
    // The selection the history is at — Back and Forward have just made it — is not a new one.
    if (m_current >= 0 && (entities == m_shown || entities == m_selections[static_cast<size_t>(m_current)])) { return; }
    m_shown = entities;
    m_selections.resize(static_cast<size_t>(m_current + 1)); // a new selection cuts the forward branch off
    m_selections.push_back(std::move(entities));
    if (m_selections.size() > MAX_SELECTIONS) { m_selections.erase(m_selections.begin()); }
    m_current = static_cast<int>(m_selections.size()) - 1;
}

SelectionHistory::Entities SelectionHistory::move(int step, const std::function<bool(Panda::UUID)> &isAlive) {
    for (int i = m_current + step; i >= 0 && i < static_cast<int>(m_selections.size()); i += step) {
        Entities alive;
        for (Panda::UUID id : m_selections[static_cast<size_t>(i)]) {
            if (isAlive(id)) { alive.push_back(id); }
        }
        if (alive.empty()) { continue; }
        m_current = i;
        m_shown = alive;
        return alive;
    }
    return {};
}

void SelectionHistory::clear() {
    m_selections.clear();
    m_shown.clear();
    m_current = -1;
}

} // namespace Editor
