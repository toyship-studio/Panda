#pragma once

#include <PandaUI/Runtime/AccessibilityTree.hpp>
#include <Rain/Value.hpp>

#include <string>
#include <vector>

namespace Fern {
class Window;
}

// The elements of a window (PandaUI/Runtime/AccessibilityTree.hpp) in the words of an answer.
namespace Panda::McpTools {

using PandaUI::AccessibilityElement;
using PandaUI::AccessibilityMatch;

std::string describeElement(const AccessibilityElement &element); // `button "Add Item"`, `view #inspector`
// The elements a view is in, the innermost first: the view itself when it is one, then the ones
// around it. A part of an element (the title of a button) is not named: the element is.
std::vector<std::string> elementsAround(PandaUI::View *view, size_t limit);
// `depth` — how many levels of what is inside the element are written; negative — all of them.
Rain::Value elementValue(const AccessibilityElement &element, double scale, int depth);

// Why a path names nothing: the segment that names nothing, where it was looked for and what is
// there to name.
std::string missingText(const std::vector<AccessibilityElement> &tree, const AccessibilityMatch &match);
std::string ambiguousText(const std::string &path, const AccessibilityMatch &match);
// What a path names nothing of may be a row a tree or a collection has not made: it is out of
// sight. Asked for, it is there after the next update.
void askForRow(const PandaUI::Context &context, const AccessibilityMatch &match);

bool isInside(const PandaUI::View *view, const PandaUI::View *container);
// Window points per pixel of a screenshot of the window asked with the width `of`.
double pointsPerScreenshotPixel(Fern::Window &window, double of);

} // namespace Panda::McpTools
