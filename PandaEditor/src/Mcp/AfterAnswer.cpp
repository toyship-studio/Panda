#include "Mcp/AfterAnswer.hpp"

#include "Project/System/SystemTools.hpp"

#include <Panda/Mcp/McpServer.hpp>

#include <utility>

namespace Panda::McpTools {

void AfterAnswer::run(std::function<void()> action) {
    m_action = std::move(action);
    m_frames = 0;
}

void AfterAnswer::update(const Mcp::Server &server) {
    if (!m_action || server.hasUnsentData()) { return; }
    // The answer has left the process; a couple of frames more and the client has it.
    if (++m_frames < 3) { return; }
    const std::function<void()> action = std::exchange(m_action, nullptr);
    // The unsaved documents were asked about by the tool (`discard`): the question is answered.
    SystemTools::Unattended unattended(SystemTools::SaveChangesChoice::DontSave);
    action();
}

} // namespace Panda::McpTools
