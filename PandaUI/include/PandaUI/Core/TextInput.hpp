#pragma once

#include "PandaUI/Core/Base.hpp"

#include <string_view>

namespace PandaUI {

// A view that takes typed text: the UITextInput of UIKit, as much of it as has a caller. A view is
// a text input by deriving from this next to View (TextField) — View itself knows nothing of text.
// The context finds it in the view that has the focus (Context::focusedTextInput): what the user
// types goes to it and to no other view, a key it leaves starts no hotkey, and its caret is kept
// in sight (Context::revealCaret).
class TextInput {
public:
    virtual ~TextInput() = default;

    // Text the user typed, in UTF-8: it goes in at the caret, over the selection. What the input
    // does not take is left out (a line break in a field of one line). false — nothing went in.
    virtual bool insertText(std::string_view text) = 0;
    // The caret in the coordinates of the view, as high as its line (the caretRect(for:) of a
    // UITextInput).
    virtual Rect caretRect() const = 0;
};

} // namespace PandaUI
