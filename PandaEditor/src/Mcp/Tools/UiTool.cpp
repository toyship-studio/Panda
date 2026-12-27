#include "Mcp/Answers.hpp"
#include "Mcp/Picture.hpp"
#include "Mcp/Tools.hpp"
#include "Mcp/Window/Elements.hpp"
#include "Mcp/Window/Target.hpp"

#include "App/EditorLayer.hpp"

#include <algorithm>
#include <memory>
#include <optional>

namespace Panda::McpTools {

namespace {

    struct Query {
        std::string path;
        std::string window;
        int depth = -1;
        double of = PICTURE_WIDTH;
        // What the call waits for besides the path: nothing by it, so many elements, this value, this label.
        bool gone = false;
        int count = -1;
        std::optional<std::string> value;
        std::optional<std::string> label;
        double deadline = 0.0;
    };

    std::optional<std::string> textArgument(const Rain::Value &arguments, const char *name) {
        const Rain::Value *value = arguments.isObject() ? arguments.find(name) : nullptr;
        return value != nullptr && value->isString() ? std::optional<std::string>(value->getString()) : std::nullopt;
    }

    struct Place {
        PandaUI::Context *context = nullptr;
        Fern::Window *window = nullptr;
    };

    // The window the user has in front, unless the call names one.
    Place findPlace(EditorLayer &editor, const std::string &name) {
        if (name == "main") { return {&editor.ui().context(), editor.window()}; }
        if (name == "settings" || name == "export") {
            return {editor.ui().auxiliaryContext(), editor.ui().auxiliaryWindow()};
        }
        return {&inputContext(editor), inputWindow(editor)};
    }

    // Why what the path names is not what the call waits for; empty — it is.
    std::string
    unmet(const Query &query, const std::vector<AccessibilityElement> &tree, const AccessibilityMatch &match) {
        const std::string path = "`" + query.path + "`";
        const size_t found = match.elements.size();
        if (query.gone) { return found == 0 ? std::string() : path + " is still there"; }
        if (query.count >= 0 && found != static_cast<size_t>(query.count)) {
            const std::string why =
                path + " names " + std::to_string(found) + " element(s), not " + std::to_string(query.count);
            return found == 0 ? why + ". " + missingText(tree, match) : why;
        }
        if (query.count < 0 && found == 0) { return missingText(tree, match); }
        if (!query.value && !query.label) { return {}; }
        // What an element holds or shows is asked about one element.
        if (found != 1) { return found == 0 ? missingText(tree, match) : ambiguousText(query.path, match); }
        const AccessibilityElement &element = *match.elements.front();
        if (query.value && element.value != *query.value) {
            return "The value of " + path + " is \"" + element.value + "\", not \"" + *query.value + "\"";
        }
        if (query.label && element.label != *query.label) {
            return "The label of " + path + " is \"" + element.label + "\", not \"" + *query.label + "\"";
        }
        return {};
    }

    std::optional<Mcp::ToolResult> look(EditorLayer &editor, const Query &query) {
        const Place place = findPlace(editor, query.window);
        if (place.context == nullptr) { return Mcp::ToolResult::error("That window is not open"); }
        if (place.window == nullptr) { return Mcp::ToolResult::error("The editor has no window"); }

        const std::vector<AccessibilityElement> tree = PandaUI::accessibilityTree(*place.context);
        std::vector<const AccessibilityElement *> answer;
        if (query.path.empty()) {
            for (const AccessibilityElement &element : tree) { answer.push_back(&element); }
        } else {
            const AccessibilityMatch match = PandaUI::findAccessibilityElements(tree, query.path);
            if (match.segments.empty()) { return Mcp::ToolResult::error("The path is empty"); }
            if (match.elements.empty() && !query.gone && query.count != 0) { askForRow(*place.context, match); }
            if (const std::string why = unmet(query, tree, match); !why.empty()) {
                if (nowSeconds() < query.deadline) { return std::nullopt; }
                return Mcp::ToolResult::error(why);
            }
            if (!query.gone) { answer = match.elements; }
        }

        const double scale = pointsPerScreenshotPixel(*place.window, query.of);
        Rain::Value elements = Rain::Value::array();
        for (const AccessibilityElement *element : answer) {
            elements.push(elementValue(*element, scale, query.depth));
        }
        Rain::Value result = Rain::Value::object();
        result.add("elements", std::move(elements));
        return textResult(Rain::writeJson(result));
    }

    Mcp::PendingResult ui(EditorLayer &editor, const Rain::Value &arguments) {
        Query query;
        query.path = Mcp::stringArgument(arguments, "path");
        query.window = Mcp::stringArgument(arguments, "window");
        query.depth = static_cast<int>(Mcp::numberArgument(arguments, "depth", -1.0));
        query.of = Mcp::numberArgument(arguments, "of", PICTURE_WIDTH);
        query.gone = Mcp::boolArgument(arguments, "gone", false);
        query.count = static_cast<int>(Mcp::numberArgument(arguments, "count", -1.0));
        query.value = textArgument(arguments, "value");
        query.label = textArgument(arguments, "label");
        if (query.window != "" && query.window != "main" && query.window != "settings" && query.window != "export") {
            return fail("window is \"main\", \"settings\" or \"export\"");
        }
        if (query.path.empty() && (query.gone || query.count >= 0 || query.value || query.label)) {
            return fail("`gone`, `count`, `value` and `label` are about what `path` names: pass `path`");
        }
        query.deadline =
            nowSeconds() + std::clamp(Mcp::numberArgument(arguments, "wait", TARGET_WAIT_SECONDS), 0.0, 30.0);
        return [&editor, query]() { return look(editor, query); };
    }

} // namespace

void addUiTool(Mcp::Server &server, EditorLayer &editor) {
    server.addTool({
        "ui",
        "The window of the editor as elements instead of pixels: what every control is (`role`: button, textField, "
        "numberField, toggle, property, section, tab, row, cell, menuItem, dialog, …), the `id` it was given, the "
        "`label` it shows, the `value` it holds (the text of a field, on / off, expanded / collapsed, the number of "
        "rows of a tree) and its `frame` [x, y, width, height] in the coordinates of a `window` screenshot; "
        "`disabled`, `selected`, `focused`, `outOfSight` when so. For the editor itself as the thing to test: find a "
        "control and read what it shows without looking at a picture. Without `path`: everything, the lowest layer "
        "first (the window, then the popups, menus and dialogs over it). `path` names elements: segments separated by "
        "`/`, each one an element inside the one before it at any depth, the first one anywhere — "
        "`inspector/Transform/Position/X`, `hierarchy/Camera`, `menu/Duplicate`. A segment is an id; where nothing "
        "has such an id — a label; else a role. `role:name` is an element of that role with that id or label "
        "(`tab:Player` where a row is named Player too); `name[2]` is the third of what the segment names. The call "
        "waits up to `wait` seconds for what `path` names to be there — or, with them, for `gone`, `count`, `value`, "
        "`label` to hold — and fails saying what is there instead. A row of a long list that is out of sight is "
        "scrolled to. `pointer` and `key` take the same path as `target`.",
        R"({"type":"object","properties":{)"
        R"("path":{"type":"string","description":"The elements to answer with (and what is in them). Without it: the whole window."},)"
        R"("depth":{"type":"integer","description":"How many levels inside each answered element to write; `more` then says how many elements were left out. Default: all."},)"
        R"("wait":{"type":"number","description":"Seconds to wait for the path (and the expectation). Default 2, at most 30; 0 — answer at once."},)"
        R"("gone":{"type":"boolean","description":"Wait until the path names nothing."},)"
        R"("count":{"type":"integer","description":"Wait until the path names exactly this many elements."},)"
        R"("value":{"type":"string","description":"Wait until the one element the path names has this value."},)"
        R"("label":{"type":"string","description":"Wait until the one element the path names has this label."},)"
        R"("window":{"type":"string","enum":["main","settings","export"],"description":"Default: the window in front — the second window of the editor (Settings, Export Game) while one is open."},)"
        R"("of":{"type":"number","description":"The width of the screenshot the frames are for. Default 1280."}}})",
        [&editor](const Rain::Value &arguments) { return ui(editor, arguments); },
    });
}

} // namespace Panda::McpTools
