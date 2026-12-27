#pragma once

#include <functional>

namespace Panda::Mcp {
class Server;
}

namespace Panda::McpTools {

// What a tool was asked for and may do only once its answer has left: the process that answers is
// the one that exits, and another project may move the server to another port.
class AfterAnswer final {
public:
    void run(std::function<void()> action);
    void update(const Mcp::Server &server); // once a frame

private:
    std::function<void()> m_action;
    int m_frames = 0; // since the answer has left
};

} // namespace Panda::McpTools
