#include "Mcp/Answers.hpp"
#include "Mcp/Picture.hpp"
#include "Mcp/Tools.hpp"
#include "Mcp/Window/Elements.hpp"
#include "Mcp/Window/Gesture.hpp"
#include "Mcp/Window/Target.hpp"

#include <Fern/Window/Window.hpp>

#include <algorithm>
#include <iterator>

namespace Panda::McpTools {

namespace {

    const char *ACTIONS[] = {"click", "doubleClick", "rightClick", "move",  "down",
                             "up",    "drag",        "scroll",     "pinch", "drop"};

    // `scale` — window points per pixel of the screenshot the coordinates were read from.
    Gesture readGesture(const Rain::Value &arguments, double scale) {
        const auto point = [&](const char *x, const char *y) {
            return PandaUI::Point(
                static_cast<float>(Mcp::numberArgument(arguments, x, 0.0) * scale),
                static_cast<float>(Mcp::numberArgument(arguments, y, 0.0) * scale)
            );
        };
        Gesture gesture;
        gesture.action = Mcp::stringArgument(arguments, "action", "click");
        gesture.at = point("x", "y");
        gesture.to = point("toX", "toY");
        // The button of a drag, a down and an up; a click names its button by its action.
        const std::string button = Mcp::stringArgument(arguments, "button", "left");
        gesture.button = button == "right"    ? PandaUI::PointerButton::Right
                         : button == "middle" ? PandaUI::PointerButton::Middle
                                              : PandaUI::PointerButton::Left;
        gesture.shift = Mcp::boolArgument(arguments, "shift", false);
        gesture.alt = Mcp::boolArgument(arguments, "alt", false);
        gesture.control = Mcp::boolArgument(arguments, "ctrl", false);
        gesture.super = Mcp::boolArgument(arguments, "super", false);
        gesture.steps = static_cast<int>(std::clamp(Mcp::numberArgument(arguments, "steps", 0.0), 0.0, 240.0));
        gesture.scrollDelta = PandaUI::Point(
            static_cast<float>(Mcp::numberArgument(arguments, "dx", 0.0)),
            static_cast<float>(-Mcp::numberArgument(arguments, "dy", 0.0))
        );
        gesture.trackpad = Mcp::boolArgument(arguments, "trackpad", false);
        gesture.magnification = static_cast<float>(Mcp::numberArgument(arguments, "scale", 0.0));
        if (const Rain::Value *files = arguments.isObject() ? arguments.find("files") : nullptr;
            files && files->isArray()) {
            for (const Rain::Value &file : files->items()) {
                if (file.isString()) { gesture.files.push_back(file.getString()); }
            }
        }
        return gesture;
    }

    Target readTarget(const Rain::Value &arguments, const std::string &path, const char *at) {
        double share[2] = {0.5, 0.5};
        Mcp::numbersArgument(arguments, at, share, 2);
        Target target;
        target.path = path;
        target.at = PandaUI::Point(static_cast<float>(share[0]), static_cast<float>(share[1]));
        return target;
    }

    Mcp::PendingResult pointer(EditorLayer &editor, const Rain::Value &arguments) {
        Fern::Window *window = inputWindow(editor);
        if (window == nullptr) { return fail("The editor has no window"); }
        const Fern::Size size = window->getSize();
        if (size.width <= 0.f || size.height <= 0.f) { return fail("The window of the editor has no size"); }
        const Gesture gesture = readGesture(
            arguments, pointsPerScreenshotPixel(*window, Mcp::numberArgument(arguments, "of", PICTURE_WIDTH))
        );
        if (std::find(std::begin(ACTIONS), std::end(ACTIONS), gesture.action) == std::end(ACTIONS)) {
            return fail("action is click, doubleClick, rightClick, move, down, up, drag, scroll, pinch or drop");
        }
        if (gesture.action == "drop" && gesture.files.empty()) {
            return fail("drop: pass `files`, the paths of the files the file manager drops");
        }

        // The place of the gesture: a point of a screenshot, or an element by its path.
        const std::string from = Mcp::stringArgument(arguments, "target");
        const std::string to = Mcp::stringArgument(arguments, "toTarget");
        const bool hasPoint = arguments.isObject() && arguments.find("x") != nullptr && arguments.find("y") != nullptr;
        if (from.empty() && !hasPoint) {
            return fail(
                "Pass `target` (the path of an element, see `ui`) or `x` and `y` (a point of a `window` screenshot)"
            );
        }
        if (from.empty() && to.empty()) { return playInput(editor, gestureSteps(gesture)); }
        std::vector<Target> targets;
        if (!from.empty()) { targets.push_back(readTarget(arguments, from, "at")); }
        if (!to.empty()) {
            targets.push_back(readTarget(arguments, to, "toAt"));
            targets.back().takesPress = false; // the drop goes to whatever takes it there
        }
        const double wait = std::clamp(Mcp::numberArgument(arguments, "wait", TARGET_WAIT_SECONDS), 0.0, 30.0);
        const bool startsAtTarget = !from.empty();
        const bool endsAtTarget = !to.empty();
        return playAtTargets(
            editor, std::move(targets), wait,
            [gesture, startsAtTarget, endsAtTarget](const std::vector<PandaUI::Point> &points) {
                Gesture placed = gesture;
                if (startsAtTarget) { placed.at = points.front(); }
                if (endsAtTarget) { placed.to = points.back(); }
                return gestureSteps(placed);
            }
        );
    }

} // namespace

void addPointerTool(Mcp::Server &server, EditorLayer &editor) {
    server.addTool({
        "pointer",
        "A gesture of the mouse in the editor window, made where the user would make it: for the editor itself as the "
        "thing to test — a button, a menu, a field, a drag, the gizmo and the camera of the World view. The place is "
        "an element by its path (`target`, see `ui`: the gesture goes to its middle, or to `at` in it; the call waits "
        "for the element to be there, scrolls it into sight, and fails when it is disabled or something lies over it) "
        "or a point of a `window` screenshot (`x`, `y`; of the default width — pass `of` when the screenshot was "
        "asked with another `width`). `click` presses and releases; `drag` presses, moves to `toTarget` or toX, toY "
        "over a few frames and releases; `down`, `move`, `up` make a gesture in parts, with a look in between; "
        "`scroll` turns the wheel by dx, dy (`trackpad` — a two-finger swipe instead); `pinch` is the pinch of a "
        "trackpad; `drop` drops `files` of the file manager there (a folder of the Content Browser takes them; "
        "elsewhere they go into the folder it shows). Answers with what is under the pointer afterwards: the elements "
        "from the innermost out, the cursor, the element in focus. While the Settings window is open the gesture goes "
        "to it (it is in front): the coordinates are those of a `settings` screenshot.",
        R"({"type":"object","properties":{)"
        R"("action":{"type":"string","enum":["click","doubleClick","rightClick","move","down","up","drag","scroll","pinch","drop"],"description":"Default: click."},)"
        R"("files":{"type":"array","items":{"type":"string"},"description":"drop: the paths of files dropped onto the place from the file manager, as the Finder or the Explorer drops them."},)"
        R"("target":{"type":"string","description":"The path of the element the gesture goes to (see `ui`), in place of x, y."},)"
        R"("at":{"type":"array","items":{"type":"number"},"minItems":2,"maxItems":2,"description":"Where in the target, in shares of its width and height. Default [0.5, 0.5] — the middle."},)"
        R"("toTarget":{"type":"string","description":"drag: the path of the element it ends on, in place of toX, toY."},)"
        R"("toAt":{"type":"array","items":{"type":"number"},"minItems":2,"maxItems":2,"description":"drag: where in toTarget. Default the middle."},)"
        R"("wait":{"type":"number","description":"Seconds to wait for the targets. Default 2, at most 30."},)"
        R"("x":{"type":"number"},"y":{"type":"number"},)"
        R"("toX":{"type":"number","description":"drag: where it ends."},"toY":{"type":"number"},)"
        R"("button":{"type":"string","enum":["left","right","middle"],"description":"drag, down, up: the button. Default left."},)"
        R"("dx":{"type":"number","description":"scroll: the wheel, in lines; dy > 0 goes towards the end of the content (what is below comes into view)."},"dy":{"type":"number"},)"
        R"("trackpad":{"type":"boolean","description":"scroll: a two-finger swipe of the trackpad instead of a wheel (the camera of a viewport turns by it, a preview orbits)."},)"
        R"("scale":{"type":"number","description":"pinch: the share the fingers move apart by, 0.2 — 20% larger, negative — smaller."},)"
        R"("steps":{"type":"integer","description":"drag: the frames of the movement, default 8. scroll: the events of the swipe, each by dx, dy; default 1."},)"
        R"("of":{"type":"number","description":"The width of the screenshot the coordinates were read from. Default 1280."},)"
        R"("shift":{"type":"boolean"},"alt":{"type":"boolean"},"ctrl":{"type":"boolean"},"super":{"type":"boolean","description":"Command on macOS."}}})",
        [&editor](const Rain::Value &arguments) { return pointer(editor, arguments); },
    });
}

} // namespace Panda::McpTools
