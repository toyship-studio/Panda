#include "App/BackupSchedule.hpp"

#include "Project/Documents/FileDocuments.hpp"
#include "UI/EditorDialogs.hpp"

#include <Panda/Base/Base.hpp>
#include <PandaUI/Runtime/Context.hpp>

#include <algorithm>
#include <chrono>
#include <string>
#include <vector>

namespace Panda {

namespace {

    // Seconds.
    constexpr double EVERY = 10.0;
    constexpr double PAUSE = 2.0;
    constexpr double LATEST = 60.0;
    constexpr double CHEAP = 0.05;

} // namespace

BackupSchedule::BackupSchedule(FileDocuments &documents)
    : m_documents(documents) {}

void BackupSchedule::projectOpened() {
    m_offered = false;
}

void BackupSchedule::inputHappened() {
    m_pause = 0.0;
}

void BackupSchedule::update(double deltaTime, PandaUI::Context &ui) {
    if (!m_offered && !ui.modals().isPresenting()) {
        m_offered = true;
        offerLeftBackups(ui);
    }
    m_pause += deltaTime;
    m_wait += deltaTime;
    if (!isTime()) { return; }
    m_wait = 0.0;
    const auto begun = std::chrono::steady_clock::now();
    if (m_documents.backUp() > 0) {
        m_cost = std::chrono::duration<double>(std::chrono::steady_clock::now() - begun).count();
    }
}

bool BackupSchedule::isTime() const {
    if (m_wait < std::max(EVERY, m_cost * 100.0)) { return false; }
    const bool paused = m_pause >= std::max(PAUSE, m_cost * 3.0);
    return paused || (m_cost < CHEAP && m_wait >= LATEST);
}

void BackupSchedule::offerLeftBackups(PandaUI::Context &ui) {
    const std::vector<std::string> left = m_documents.leftBackups();
    if (left.empty()) { return; }
    Editor::showRestoreDialog(
        &ui,
        left,
        [this, count = left.size()] {
            m_documents.restoreLeftBackups();
            LOG_INFO_EDITOR("Restored the unsaved changes of %zu %s.", count, count == 1 ? "document" : "documents");
        },
        [this] { m_documents.discardLeftBackups(); }
    );
}

} // namespace Panda
