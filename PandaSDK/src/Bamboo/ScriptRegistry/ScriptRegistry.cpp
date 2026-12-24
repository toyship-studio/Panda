#include "Bamboo/ScriptRegistry/ScriptRegistry.hpp"

#include <utility>

namespace Bamboo {

namespace {
    void (*s_registration)() = nullptr; // set by an initializer of another source: no initializer of its own
} // namespace

ScriptRegistry *getScriptRegistry() {
    static ScriptRegistry globalData;
    return &globalData;
}

void setScriptRegistration(void (*registration)()) {
    s_registration = registration;
}

void runScriptRegistration() {
    if (void (*registration)() = std::exchange(s_registration, nullptr)) { registration(); }
}

} // namespace Bamboo
