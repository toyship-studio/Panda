#pragma once

#include <string_view>

namespace Bamboo {

class Logger {
public:
    enum MessageType { Info = 0, Warning, Error };

    // A line of the log, of any length and from any thread.
    static void log(MessageType type, std::string_view message);
    // The same, written as printf writes it.
    static void log(MessageType type, const char *format, ...);
};

} // namespace Bamboo

#define LOG_INFO(...) Bamboo::Logger::log(Bamboo::Logger::MessageType::Info, __VA_ARGS__)
#define LOG_WARN(...) Bamboo::Logger::log(Bamboo::Logger::MessageType::Warning, __VA_ARGS__)
#define LOG_ERROR(...) Bamboo::Logger::log(Bamboo::Logger::MessageType::Error, __VA_ARGS__)
