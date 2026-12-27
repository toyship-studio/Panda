#include "Mcp/Answers.hpp"
#include "Mcp/Tools.hpp"
#include "Mcp/Window/Gesture.hpp"
#include "Mcp/Window/Target.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace Panda::McpTools {

namespace {

    PandaUI::Key keyFromName(const std::string &name) {
        using PandaUI::Key;
        if (name.size() == 1) {
            const char c = static_cast<char>(std::toupper(static_cast<unsigned char>(name[0])));
            if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) { return static_cast<Key>(c); }
            switch (c) {
                case ' ': return Key::Space;
                case ',': return Key::Comma;
                case '-': return Key::Minus;
                case '.': return Key::Period;
                case '/': return Key::Slash;
                case '=': return Key::Equal;
                default: return Key::Unknown;
            }
        }
        std::string lower = name;
        for (char &c : lower) { c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); }
        static const std::pair<const char *, Key> NAMES[] = {
            {"enter", Key::Enter},       {"return", Key::Enter}, {"escape", Key::Escape},
            {"esc", Key::Escape},        {"tab", Key::Tab},      {"backspace", Key::Backspace},
            {"delete", Key::Delete},     {"space", Key::Space},  {"up", Key::Up},
            {"down", Key::Down},         {"left", Key::Left},    {"right", Key::Right},
            {"home", Key::Home},         {"end", Key::End},      {"pageup", Key::PageUp},
            {"pagedown", Key::PageDown},
        };
        for (const auto &[text, key] : NAMES) {
            if (lower == text) { return key; }
        }
        if (lower.size() >= 2 && lower[0] == 'f') {
            const int number = std::atoi(lower.c_str() + 1);
            if (number >= 1 && number <= 12) { return static_cast<Key>(static_cast<int>(Key::F1) + number - 1); }
        }
        return Key::Unknown;
    }

    // The code points of a UTF-8 text.
    std::vector<uint32_t> codepointsOf(const std::string &text) {
        std::vector<uint32_t> result;
        for (size_t i = 0; i < text.size();) {
            const unsigned char lead = static_cast<unsigned char>(text[i]);
            int length = lead < 0x80           ? 1
                         : (lead >> 5) == 0x6  ? 2
                         : (lead >> 4) == 0xE  ? 3
                         : (lead >> 3) == 0x1E ? 4
                                               : 0;
            if (length == 0 || i + static_cast<size_t>(length) > text.size()) { break; }
            uint32_t codepoint = length == 1 ? lead : lead & (0xFFu >> (length + 1));
            for (int k = 1; k < length; ++k) {
                codepoint = (codepoint << 6) | (static_cast<unsigned char>(text[i + k]) & 0x3Fu);
            }
            result.push_back(codepoint);
            i += static_cast<size_t>(length);
        }
        return result;
    }

    Mcp::PendingResult key(EditorLayer &editor, const Rain::Value &arguments) {
        const std::string text = Mcp::stringArgument(arguments, "text");
        const std::string keyName = Mcp::stringArgument(arguments, "key");
        if (text.empty() && keyName.empty()) { return fail("Pass `key`, `text` or both"); }
        std::vector<InputStep> steps;
        for (uint32_t codepoint : codepointsOf(text)) {
            InputStep &step = steps.emplace_back();
            step.kind = InputStep::Kind::Text;
            step.codepoint = codepoint;
        }
        if (!keyName.empty()) {
            InputStep step;
            step.key = keyFromName(keyName);
            if (step.key == PandaUI::Key::Unknown) { return fail("Unknown key: " + keyName); }
            step.shift = Mcp::boolArgument(arguments, "shift", false);
            step.alt = Mcp::boolArgument(arguments, "alt", false);
            step.control = Mcp::boolArgument(arguments, "ctrl", false);
            step.super = Mcp::boolArgument(arguments, "super", false);
            for (InputStep::Kind kind : {InputStep::Kind::KeyDown, InputStep::Kind::KeyUp}) {
                step.kind = kind;
                steps.push_back(step);
            }
        }
        // What the keys set off is laid out and drawn before the answer.
        steps.resize(steps.size() + 2);

        Target target;
        target.path = Mcp::stringArgument(arguments, "target");
        if (target.path.empty()) { return playInput(editor, std::move(steps)); }
        // The element takes the keyboard by a click, as from the user; then the keys.
        const double wait = std::clamp(Mcp::numberArgument(arguments, "wait", TARGET_WAIT_SECONDS), 0.0, 30.0);
        return playAtTargets(
            editor, {target}, wait, [steps = std::move(steps)](const std::vector<PandaUI::Point> &points) {
                Gesture click;
                click.at = points.front();
                std::vector<InputStep> all = gestureSteps(click);
                all.insert(all.end(), steps.begin(), steps.end());
                return all;
            }
        );
    }

} // namespace

void addKeyTool(Mcp::Server &server, EditorLayer &editor) {
    server.addTool({
        "key",
        "Keys and text into the editor window, to the element in focus: `text` is typed character by character, `key` "
        "is pressed and released — a letter or a digit, or Enter, Escape, Tab, Backspace, Delete, Space, Up, Down, "
        "Left, Right, Home, End, PageUp, PageDown, F1..F12. With both, the text goes first. `target` (the path of an "
        "element, see `ui`) is clicked first, so that it has the keyboard; without it click a field with `pointer`. "
        "Answers like `pointer`. While the Settings window is open the keys go to it.",
        R"({"type":"object","properties":{)"
        R"("key":{"type":"string"},"text":{"type":"string"},)"
        R"("target":{"type":"string","description":"The path of the element to click before the keys."},)"
        R"("wait":{"type":"number","description":"Seconds to wait for the target. Default 2, at most 30."},)"
        R"("shift":{"type":"boolean"},"alt":{"type":"boolean"},"ctrl":{"type":"boolean"},"super":{"type":"boolean","description":"Command on macOS."}}})",
        [&editor](const Rain::Value &arguments) { return key(editor, arguments); },
    });
}

} // namespace Panda::McpTools
