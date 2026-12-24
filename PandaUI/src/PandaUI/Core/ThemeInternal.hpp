#pragma once

#include <functional>

namespace PandaUI {

// The runtime layer installs a handler to update the contexts when the theme changes: PandaUI Core
// does not depend on Context, so the link goes through this hook. It is the library's own — a
// program that installed another would cut every context off from the theme.
void setThemeChangedHandler(std::function<void()> handler);

} // namespace PandaUI
