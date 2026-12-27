#include "Mcp/Window/Target.hpp"

#include "Mcp/Answers.hpp"
#include "Mcp/Window/Elements.hpp"

#include <PandaUI/Elements/ScrollView.hpp>
#include <PandaUI/Runtime/Context.hpp>

#include <algorithm>
#include <memory>

namespace Panda::McpTools {

namespace {

    // A target on its way to a point.
    struct Search {
        Target target;
        PandaUI::Rect seen; // the frame of the element a frame ago
        bool wasSeen = false;
        PandaUI::Point point; // the answer
    };

    // Cut by what it scrolls in: the scroll views around the element bring it into sight, the inner
    // first. false — it is where they can bring it already.
    bool scrollIntoSight(const AccessibilityElement &element) {
        bool scrolled = false;
        for (PandaUI::View *view = element.view->getSuperview(); view != nullptr; view = view->getSuperview()) {
            auto *scroll = dynamic_cast<PandaUI::ScrollView *>(view);
            if (scroll == nullptr) { continue; }
            if (scroll->scrollRectToVisible(element.view->convertRectToView(element.view->getBounds(), scroll))) {
                scrolled = true;
            }
        }
        return scrolled;
    }

    // true — the element stands still where a press reaches it and search.point is in it; false —
    // not yet, `why` says what is in the way.
    bool resolve(PandaUI::Context &context, Search &search, std::string &why) {
        const Target &target = search.target;
        const std::vector<AccessibilityElement> tree = PandaUI::accessibilityTree(context);
        const AccessibilityMatch match = PandaUI::findAccessibilityElements(tree, target.path);
        if (match.segments.empty()) {
            why = "The path of the target is empty";
            return false;
        }
        if (match.elements.empty()) {
            askForRow(context, match);
            search.wasSeen = false;
            why = missingText(tree, match);
            return false;
        }
        if (match.elements.size() > 1) {
            search.wasSeen = false;
            why = ambiguousText(target.path, match);
            return false;
        }
        const AccessibilityElement &element = *match.elements.front();
        const std::string name = "`" + target.path + "` (" + describeElement(element) + ")";
        if (!element.enabled) {
            why = name + " is disabled";
            return false;
        }
        const PandaUI::Rect &frame = element.frame;
        const PandaUI::Rect &visible = element.visible;
        if (visible.size.width < frame.size.width || visible.size.height < frame.size.height) {
            if (scrollIntoSight(element)) {
                search.wasSeen = false;
                why = name + " is being scrolled into sight";
                return false;
            }
            if (!element.inSight()) {
                why = name + " is out of sight: what it is in leaves no part of it in the window";
                return false;
            }
        }
        // It stands still: the same place two frames in a row (a section that opens, a popup that
        // arrives move what is in them).
        const bool still = search.wasSeen && frame.origin.x == search.seen.origin.x &&
                           frame.origin.y == search.seen.origin.y && frame.size.width == search.seen.size.width &&
                           frame.size.height == search.seen.size.height;
        search.seen = frame;
        search.wasSeen = true;
        if (!still) {
            why = name + " is moving";
            return false;
        }
        search.point = PandaUI::Point(
            visible.origin.x + visible.size.width * std::clamp(target.at.x, 0.f, 1.f),
            visible.origin.y + visible.size.height * std::clamp(target.at.y, 0.f, 1.f)
        );
        if (!target.takesPress) { return true; }
        // What a press at the point reaches is the element, a part of it, or — where the element
        // takes no input itself (a label in a row) — what it is in. Anything else lies over it.
        PandaUI::View *hit = context.viewAt(search.point);
        if (hit != nullptr && (isInside(hit, element.view) || isInside(element.view, hit))) { return true; }
        const std::vector<std::string> over = elementsAround(hit, 1);
        why = name + " is covered" + (over.empty() ? std::string() : " by " + over.front());
        return false;
    }

} // namespace

Mcp::PendingResult playAtTargets(
    EditorLayer &editor,
    std::vector<Target> targets,
    double wait,
    std::function<std::vector<InputStep>(const std::vector<PandaUI::Point> &)> steps
) {
    struct State {
        std::vector<Search> searches;
        double deadline = 0.0;
        Mcp::PendingResult playing;
    };
    auto state = std::make_shared<State>();
    for (Target &target : targets) { state->searches.emplace_back().target = std::move(target); }
    state->deadline = nowSeconds() + wait;
    return [&editor, state, steps = std::move(steps)]() -> std::optional<Mcp::ToolResult> {
        if (state->playing) { return state->playing(); }
        std::vector<PandaUI::Point> points;
        for (Search &search : state->searches) {
            std::string why;
            if (!resolve(inputContext(editor), search, why)) {
                if (nowSeconds() < state->deadline) { return std::nullopt; }
                return Mcp::ToolResult::error(why);
            }
            points.push_back(search.point);
        }
        state->playing = playInput(editor, steps(points));
        return state->playing();
    };
}

} // namespace Panda::McpTools
