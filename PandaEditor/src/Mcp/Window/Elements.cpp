#include "Mcp/Window/Elements.hpp"

#include <Fern/Window/Window.hpp>
#include <PandaUI/Core/View.hpp>
#include <PandaUI/Runtime/Context.hpp>

#include <algorithm>
#include <cmath>

namespace Panda::McpTools {

namespace {

    constexpr size_t NAMES_IN_AN_ERROR = 24;

    std::string describe(const std::string &role, const std::string &id, const std::string &label) {
        std::string text = role;
        if (!id.empty()) { text += " #" + id; }
        if (!label.empty()) { text += " \"" + label + "\""; }
        return text;
    }

    void appendNames(const std::vector<AccessibilityElement> &elements, std::vector<std::string> &names) {
        for (const AccessibilityElement &element : elements) {
            const std::string &name = element.name();
            if (std::find(names.begin(), names.end(), name) == names.end()) { names.push_back(name); }
        }
    }

    std::string pathPrefix(const AccessibilityMatch &match, size_t count) {
        std::string prefix;
        for (size_t i = 0; i < count && i < match.segments.size(); ++i) {
            if (i > 0) { prefix += "/"; }
            prefix += match.segments[i];
        }
        return prefix;
    }

    // Asks every view that makes its rows on demand, `view` and what is in it, for the row `name`.
    void revealIn(PandaUI::View &view, const std::string &name) {
        view.revealAccessibilityElement(name);
        for (const std::shared_ptr<PandaUI::View> &subview : view.getSubviews()) {
            if (subview->isShown()) { revealIn(*subview, name); }
        }
    }

} // namespace

std::string describeElement(const AccessibilityElement &element) {
    return describe(element.role, element.id, element.label);
}

std::vector<std::string> elementsAround(PandaUI::View *view, size_t limit) {
    std::vector<PandaUI::View *> chain;
    for (; view != nullptr; view = view->getSuperview()) { chain.push_back(view); }
    std::vector<std::string> names; // the outermost first
    for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
        PandaUI::Accessibility described;
        (*it)->describeAccessibility(described);
        const std::string &id = (*it)->getAccessibilityIdentifier();
        if (described.role == nullptr && id.empty()) { continue; }
        names.push_back(describe(described.role != nullptr ? described.role : "view", id, described.label));
        if (described.atomic) { break; }
    }
    std::reverse(names.begin(), names.end());
    if (names.size() > limit) { names.resize(limit); }
    return names;
}

Rain::Value elementValue(const AccessibilityElement &element, double scale, int depth) {
    Rain::Value value = Rain::Value::object();
    value.add("role", element.role);
    if (!element.id.empty()) { value.add("id", element.id); }
    if (!element.label.empty()) { value.add("label", element.label); }
    if (!element.value.empty()) { value.add("value", element.value); }
    Rain::Value frame = Rain::Value::array();
    for (float side :
         {element.frame.origin.x, element.frame.origin.y, element.frame.size.width, element.frame.size.height}) {
        frame.push(static_cast<int>(std::lround(side / scale)));
    }
    value.add("frame", std::move(frame));
    if (!element.enabled) { value.add("disabled", true); }
    if (element.selected) { value.add("selected", true); }
    if (element.focused) { value.add("focused", true); }
    if (!element.inSight()) { value.add("outOfSight", true); }
    if (element.children.empty()) { return value; }
    if (depth == 0) {
        value.add("more", static_cast<unsigned>(element.children.size()));
        return value;
    }
    Rain::Value children = Rain::Value::array();
    for (const AccessibilityElement &child : element.children) { children.push(elementValue(child, scale, depth - 1)); }
    value.add("children", std::move(children));
    return value;
}

std::string missingText(const std::vector<AccessibilityElement> &tree, const AccessibilityMatch &match) {
    std::string text = "No element `" + match.segments[match.resolved] + "`";
    std::vector<std::string> names;
    if (match.resolved == 0) {
        text += " in the window.";
        appendNames(tree, names);
    } else {
        text += " in `" + pathPrefix(match, match.resolved) + "`.";
        for (const AccessibilityElement *element : match.scope) { appendNames(element->children, names); }
    }
    if (names.empty()) { return text + " Nothing is there."; }
    text += " There: ";
    for (size_t i = 0; i < names.size() && i < NAMES_IN_AN_ERROR; ++i) {
        if (i > 0) { text += ", "; }
        text += "`" + names[i] + "`";
    }
    if (names.size() > NAMES_IN_AN_ERROR) {
        text += ", and " + std::to_string(names.size() - NAMES_IN_AN_ERROR) + " more";
    }
    return text + ".";
}

std::string ambiguousText(const std::string &path, const AccessibilityMatch &match) {
    std::string text = "`" + path + "` names " + std::to_string(match.elements.size()) + " elements:";
    for (size_t i = 0; i < match.elements.size() && i < 6; ++i) {
        text += (i > 0 ? ", " : " ") + describeElement(*match.elements[i]);
    }
    if (match.elements.size() > 6) { text += ", …"; }
    return text + ". Say which one: `" + match.segments.back() + "[0]` is the first.";
}

void askForRow(const PandaUI::Context &context, const AccessibilityMatch &match) {
    const std::string &name = match.segments[match.resolved];
    if (match.resolved == 0) {
        for (PandaUI::View *shown : context.subviews()) { revealIn(*shown, name); }
    } else {
        for (const AccessibilityElement *element : match.scope) { revealIn(*element->view, name); }
    }
}

bool isInside(const PandaUI::View *view, const PandaUI::View *container) {
    for (; view != nullptr; view = view->getSuperview()) {
        if (view == container) { return true; }
    }
    return false;
}

double pointsPerScreenshotPixel(Fern::Window &window, double of) {
    const Fern::Size size = window.getSize();
    const Fern::Size dpi = window.getDpi();
    const double imageWidth = std::min(std::max(of, 1.0), static_cast<double>(size.width) * dpi.width);
    return imageWidth > 0.0 ? static_cast<double>(size.width) / imageWidth : 1.0;
}

} // namespace Panda::McpTools
