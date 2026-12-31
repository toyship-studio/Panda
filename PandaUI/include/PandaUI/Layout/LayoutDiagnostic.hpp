#pragma once

#include <cstdint>
#include <string>

namespace PandaUI {

// What names an item of a layout: a view (View::layoutID) or, in a direct call of the solver, a
// rectangle, by a number the caller chooses. 0 names nothing.
using LayoutID = uint64_t;

// Whether a layout gave frames, and why it did not.
enum class LayoutStatus : uint8_t {
    Ok,
    Conflict,      // the required conditions cannot hold together
    Ambiguous,     // the conditions leave more than one result
    InvalidInput,  // an item nobody knows, a number that is none, a priority out of its range
    LimitExceeded, // more work or memory than was allowed
    OwnerConflict, // a frame two layouts would give
};

// What a layout says of what it was asked. When it is not Ok there are no frames: what was to
// be placed stays where it was.
struct LayoutDiagnostic {
    LayoutStatus status = LayoutStatus::Ok;
    std::string message;     // for a person: what is wrong, and with what
    LayoutID item = 0;       // the item it is about; 0 — none in particular
    int32_t constraint = -1; // the condition it is about, by its place among those given; -1 — none

    bool isOk() const {
        return status == LayoutStatus::Ok;
    }
};

} // namespace PandaUI
