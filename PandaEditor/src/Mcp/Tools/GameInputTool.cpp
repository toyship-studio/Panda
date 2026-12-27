#include "Mcp/Answers.hpp"
#include "Mcp/Tools.hpp"

#include "App/EditorLayer.hpp"

#include <Fern/Events/KeyEvents.hpp>
#include <Fern/Events/MouseEvents.hpp>
#include <Fern/Events/TouchEvents.hpp>
#include <Panda/GameLogic/Input.hpp>

#include <algorithm>
#include <cctype>
#include <memory>

namespace Panda::McpTools {

namespace {

    struct Finger {
        int id = 0;
        glm::vec2 at{0.f};
        glm::vec2 to{0.f};
    };

    // What a call describes — points of the game view — and how far it has come.
    struct GameGesture {
        std::vector<Fern::Key> keys;
        bool hasMouse = false;
        glm::vec2 mouse{0.f};
        glm::vec2 mouseTo{0.f};
        bool hasButton = false;
        Fern::MouseButton button = Fern::MouseButton::LEFT;
        double scroll = 0.0;
        std::vector<Finger> fingers;
        double seconds = 0.15;

        double started = 0.0;
        int frame = 0;
        glm::vec2 last{0.f}; // where the mouse is
    };

    bool keyFromName(const std::string &name, Fern::Key &key) {
        std::string upper;
        for (char c : name) { upper += static_cast<char>(std::toupper(static_cast<unsigned char>(c))); }
        if (upper.size() == 1 && upper[0] >= 'A' && upper[0] <= 'Z') {
            key = static_cast<Fern::Key>(static_cast<int>(Fern::Key::KEY_A) + (upper[0] - 'A'));
            return true;
        }
        if (upper.size() == 1 && upper[0] >= '0' && upper[0] <= '9') {
            key = static_cast<Fern::Key>(static_cast<int>(Fern::Key::KEY_0) + (upper[0] - '0'));
            return true;
        }
        static const std::pair<const char *, Fern::Key> NAMES[] = {
            {"SPACE", Fern::Key::KEY_SPACE},
            {"SHIFT", Fern::Key::KEY_LEFT_SHIFT},
            {"CONTROL", Fern::Key::KEY_LEFT_CONTROL},
            {"ALT", Fern::Key::KEY_LEFT_ALT},
            {"ESCAPE", Fern::Key::KEY_ESCAPE},
            {"TAB", Fern::Key::KEY_TAB},
            {"ENTER", Fern::Key::KEY_ENTER},
            {"BACKSPACE", Fern::Key::KEY_BACKSPACE},
            {"UP", Fern::Key::KEY_UP},
            {"DOWN", Fern::Key::KEY_DOWN},
            {"LEFT", Fern::Key::KEY_LEFT},
            {"RIGHT", Fern::Key::KEY_RIGHT},
        };
        for (const auto &[text, value] : NAMES) {
            if (upper != text) { continue; }
            key = value;
            return true;
        }
        return false;
    }

    // An id of its own, as a window gives one to every finger (Fern/Events/TouchEvents.hpp): two
    // gestures that follow each other, or overlap, are different fingers to the game.
    int nextFingerId() {
        static int last = 7000;
        return ++last;
    }

    const Rain::Value *arrayArgument(const Rain::Value &arguments, const char *name) {
        const Rain::Value *value = arguments.isObject() ? arguments.find(name) : nullptr;
        return value != nullptr && value->isArray() ? value : nullptr;
    }

    // Why the arguments describe no gesture; empty — `gesture` is read.
    std::string readGesture(const Rain::Value &arguments, GameGesture &gesture) {
        const Rect frame = Input::getViewportFrame();
        const double of = Mcp::numberArgument(arguments, "of", 0.0);
        const float scale = of > 0.0 && frame.size.width > 0.f ? frame.size.width / static_cast<float>(of) : 1.f;
        const auto readPoint = [scale](const Rain::Value *value, glm::vec2 &point) {
            if (value == nullptr || !value->isArray() || value->size() != 2) { return false; }
            const auto &numbers = value->items();
            if (!numbers[0].isNumber() || !numbers[1].isNumber()) { return false; }
            point = glm::vec2(numbers[0].getFloat(), numbers[1].getFloat()) * scale;
            return true;
        };

        gesture.seconds = std::clamp(Mcp::numberArgument(arguments, "seconds", 0.15), 0.02, 30.0);
        gesture.scroll = Mcp::numberArgument(arguments, "scroll", 0.0);
        if (const Rain::Value *keys = arrayArgument(arguments, "keys")) {
            for (const Rain::Value &name : keys->items()) {
                const std::string text = name.isString() ? name.getString() : "?";
                if (!keyFromName(text, gesture.keys.emplace_back())) { return "Unknown key: " + text; }
            }
        }
        if (arguments.isObject() && arguments.find("mouse") != nullptr) {
            gesture.hasMouse = true;
            if (!readPoint(arguments.find("mouse"), gesture.mouse)) { return "mouse is [x, y]"; }
            gesture.mouseTo = gesture.mouse;
            if (arguments.find("to") != nullptr && !readPoint(arguments.find("to"), gesture.mouseTo)) {
                return "to is [x, y]";
            }
        }
        if (const std::string button = Mcp::stringArgument(arguments, "button"); !button.empty()) {
            gesture.hasButton = true;
            gesture.button = button == "right"    ? Fern::MouseButton::RIGHT
                             : button == "middle" ? Fern::MouseButton::MIDDLE
                                                  : Fern::MouseButton::LEFT;
        }
        if (const Rain::Value *touches = arrayArgument(arguments, "touches")) {
            for (const Rain::Value &touch : touches->items()) {
                Finger &finger = gesture.fingers.emplace_back();
                finger.id = nextFingerId();
                if (!touch.isObject() || !readPoint(touch.find("at"), finger.at)) {
                    return "a touch is {\"at\": [x, y], \"to\": [x, y]}";
                }
                finger.to = finger.at;
                if (touch.find("to") != nullptr && !readPoint(touch.find("to"), finger.to)) {
                    return "to of a touch is [x, y]";
                }
            }
        }
        return {};
    }

    // A frame of the gesture: the input goes the way the events of the window go (Input::onEvent),
    // before the frame of the game, so its update sees it this frame. true — this was the last one.
    bool playFrame(EditorLayer &editor, GameGesture &gesture) {
        Fern::Window *window = editor.window();
        const Rect view = Input::getViewportFrame();
        const glm::vec2 origin(view.origin.x, view.origin.y);
        const auto post = [&editor](Fern::Event &&event) { editor.postGameEvent(event); };
        const auto postAtMouse = [&](auto event) {
            event.hasPosition = gesture.hasMouse;
            event.x = origin.x + gesture.last.x;
            event.y = origin.y + gesture.last.y;
            post(std::move(event));
        };

        const double now = nowSeconds();
        const bool first = gesture.frame == 0;
        if (first) { gesture.started = now; }
        const float t = static_cast<float>(std::clamp((now - gesture.started) / gesture.seconds, 0.0, 1.0));
        const bool last = gesture.frame > 1 && t >= 1.f;
        if (gesture.hasMouse) {
            const glm::vec2 mouse = gesture.mouse + (gesture.mouseTo - gesture.mouse) * t;
            const glm::vec2 delta = first ? glm::vec2(0.f) : mouse - gesture.last;
            post(Fern::MouseMovedEvent(origin.x + mouse.x, origin.y + mouse.y, delta.x, delta.y, window));
            gesture.last = mouse;
        }
        if (first) {
            for (Fern::Key key : gesture.keys) { post(Fern::KeyPressedEvent(key, window)); }
            if (gesture.scroll != 0.0) {
                postAtMouse(Fern::MouseScrolledEvent(0.0, gesture.scroll, false, false, true, window));
            }
            if (gesture.hasButton) { postAtMouse(Fern::MouseKeyEvent(gesture.button, true, window)); }
        }
        for (const Finger &finger : gesture.fingers) {
            const glm::vec2 at = origin + finger.at + (finger.to - finger.at) * t;
            if (first) {
                post(Fern::TouchBeganEvent(finger.id, at.x, at.y, window));
            } else {
                post(Fern::TouchMovedEvent(finger.id, at.x, at.y, window));
            }
        }
        if (last) {
            for (Fern::Key key : gesture.keys) { post(Fern::KeyReleasedEvent(key, window)); }
            if (gesture.hasButton) { postAtMouse(Fern::MouseKeyEvent(gesture.button, false, window)); }
            for (const Finger &finger : gesture.fingers) { post(Fern::TouchEndedEvent(finger.id, window)); }
        }
        gesture.frame++;
        return last;
    }

    Mcp::PendingResult gameInput(EditorLayer &editor, const Rain::Value &arguments) {
        if (!editor.isPlaying()) { return fail("The game is not playing: `play` first"); }
        auto gesture = std::make_shared<GameGesture>();
        if (const std::string problem = readGesture(arguments, *gesture); !problem.empty()) { return fail(problem); }
        editor.setGameDriven(true);
        return [&editor, gesture]() -> std::optional<Mcp::ToolResult> {
            if (!playFrame(editor, *gesture)) { return std::nullopt; }
            // The releases are seen by the next frame; the game keeps the input for it.
            return textResult("Done in " + std::to_string(gesture->frame) + " frames.");
        };
    }

} // namespace

void addGameInputTool(Mcp::Server &server, EditorLayer &editor) {
    server.addTool({
        "game_input",
        "Plays the game while it runs in Play: keys, the mouse and fingers go into the input of the game "
        "(Bamboo::Input), not into the editor — what `pointer` and `key` are for the editor, this is for the game. "
        "One call is one gesture over `seconds` (default 0.15): `keys` are held for the time (W, A, S, D, Space, "
        "Shift, Control, Alt, Escape, Tab, Enter, Up, Down, Left, Right, a letter, a digit); `mouse` [x, y] puts the "
        "pointer there and `to` [x, y] moves it there over the time (a drag when a `button` is held: left, right, "
        "middle — pressed at the start, released at the end); `scroll` turns the wheel by that many notches at the "
        "start; `touches` are fingers, each {\"at\": [x, y], \"to\": [x, y]} — down at the start, moving, up at the "
        "end (two at once: a stick and a look). Points are those of the Game view (the space of "
        "ApplicationAPI::getWidth / getHeight; a `game` screenshot of the default width is in the same points when "
        "the view is 1280 wide — pass `of` with the width of the screenshot the points were read from). From the "
        "first gesture until Stop the game has the input whatever has the focus (the editor of a test runs in the "
        "background), and a cursor the game locks is one of its own: the real one stays free, and the moves of "
        "`mouse` turn the view of a game that looks around with a locked cursor. Answers when it is over.",
        R"({"type":"object","properties":{)"
        R"("keys":{"type":"array","items":{"type":"string"}},)"
        R"("seconds":{"type":"number","description":"How long the gesture lasts. Default 0.15, at most 30."},)"
        R"("mouse":{"type":"array","items":{"type":"number"},"minItems":2,"maxItems":2},)"
        R"("to":{"type":"array","items":{"type":"number"},"minItems":2,"maxItems":2,"description":"Where the mouse ends."},)"
        R"("button":{"type":"string","enum":["left","right","middle"]},)"
        R"("scroll":{"type":"number","description":"Notches of the wheel, positive — away from the user."},)"
        R"("touches":{"type":"array","items":{"type":"object","properties":{"at":{"type":"array","items":{"type":"number"}},"to":{"type":"array","items":{"type":"number"}}}}},)"
        R"("of":{"type":"number","description":"The width of the screenshot the points were read from; default: points of the view."}}})",
        [&editor](const Rain::Value &arguments) { return gameInput(editor, arguments); },
    });
}

} // namespace Panda::McpTools
