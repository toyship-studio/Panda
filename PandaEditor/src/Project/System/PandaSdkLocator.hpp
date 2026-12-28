#pragma once

#include <Panda/Assets/Base/Path.hpp>

#include <optional>

namespace Panda {

// The PandaSDK of this editor: next to it (in its bundle, in bin/) or in a folder above.
std::optional<path_t> findPandaSdk();

// The files of a project reach the SDK by one path, `.Panda/sdk`, and name no folder of a machine:
// it is a link the editor makes when it opens a project and before a build. A real folder there is
// a PandaSDK the project brings itself, and stays. false — the link could not be made.
bool linkPandaSdk(const path_t &project);

} // namespace Panda
