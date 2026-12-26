#include "Bamboo/Logger.hpp"
#include "Panda/OuterScriptHook.hpp"

#include <cstdarg>
#include <cstdio>
#include <string>

namespace Bamboo {

void Logger::log(MessageType type, std::string_view message) {
    Panda::ExternalCalls::console_Log(type, std::string(message).c_str());
}

void Logger::log(MessageType type, const char *format, ...) {
    va_list arguments;
    va_start(arguments, format);
    va_list measured;
    va_copy(measured, arguments);
    const int length = std::vsnprintf(nullptr, 0, format, measured);
    va_end(measured);
    std::string message(length > 0 ? static_cast<size_t>(length) : 0, '\0');
    std::vsnprintf(message.data(), message.size() + 1, format, arguments);
    va_end(arguments);
    log(type, std::string_view(message));
}

} // namespace Bamboo
