#include "Mcp/Window/Input.hpp"

#include "App/EditorLayer.hpp"
#include "Mcp/Answers.hpp"
#include "Mcp/Window/Elements.hpp"
#include "Project/System/SystemTools.hpp"

#include <PandaUI/Runtime/Context.hpp>

#include <memory>

namespace Panda::McpTools {

namespace {

    const char *cursorName(PandaUI::Cursor cursor) {
        switch (cursor) {
            case PandaUI::Cursor::IBeam: return "text";
            case PandaUI::Cursor::Crosshair: return "crosshair";
            case PandaUI::Cursor::PointingHand: return "hand";
            case PandaUI::Cursor::ResizeEW: return "resize-horizontal";
            case PandaUI::Cursor::ResizeNS: return "resize-vertical";
            case PandaUI::Cursor::ResizeNESW: return "resize-nesw";
            case PandaUI::Cursor::ResizeNWSE: return "resize-nwse";
            case PandaUI::Cursor::ResizeAll: return "move";
            case PandaUI::Cursor::NotAllowed: return "not-allowed";
            case PandaUI::Cursor::Inherit:
            case PandaUI::Cursor::Arrow: return "arrow";
        }
        return "arrow";
    }

    Mcp::ToolResult underPointer(PandaUI::Context &context) {
        Rain::Value under = Rain::Value::array();
        for (const std::string &name : elementsAround(context.getHoveredView(), 6)) { under.push(name); }
        const std::vector<std::string> focused = elementsAround(context.getFocusedView(), 1);
        Rain::Value answer = Rain::Value::object();
        answer.add("under", std::move(under));
        answer.add("cursor", cursorName(context.getCurrentCursor()));
        answer.add("focus", focused.empty() ? Rain::Value() : Rain::Value(focused.front()));
        return textResult(Rain::writeJson(answer));
    }

    // An event of the UI with what every kind of them has: the keys held with it.
    template<class Event>
    Event makeEvent(const InputStep &step) {
        Event event;
        event.isShiftDown = step.shift;
        event.isControlDown = step.control;
        event.isAltDown = step.alt;
        event.isSuperDown = step.super;
        return event;
    }

    void playStep(EditorLayer &editor, const InputStep &step, double timestamp) {
        PandaUI::Context &context = inputContext(editor);
        auto pointerEvent = [&step, timestamp] {
            PandaUI::PointerEvent event = makeEvent<PandaUI::PointerEvent>(step);
            event.type = PandaUI::PointerType::Mouse;
            event.timestamp = timestamp;
            event.position = step.position;
            return event;
        };
        switch (step.kind) {
            case InputStep::Kind::Move: {
                PandaUI::PointerEvent event = pointerEvent();
                const PandaUI::Point last = context.getMousePosition();
                event.delta = PandaUI::Point(step.position.x - last.x, step.position.y - last.y);
                context.handlePointerMove(event);
                break;
            }
            case InputStep::Kind::Down: {
                if (step.newClick) { context.forgetLastClick(); }
                PandaUI::PointerEvent event = pointerEvent();
                event.button = step.button;
                context.handlePointerDown(event);
                break;
            }
            case InputStep::Kind::Up: {
                PandaUI::PointerEvent event = pointerEvent();
                event.button = step.button;
                context.handlePointerUp(event);
                break;
            }
            case InputStep::Kind::Scroll: {
                PandaUI::ScrollEvent event = makeEvent<PandaUI::ScrollEvent>(step);
                event.timestamp = timestamp;
                event.position = step.position;
                event.delta = step.delta;
                event.isTrackpad = step.trackpad;
                event.magnification = step.magnification;
                context.handleScroll(event);
                break;
            }
            case InputStep::Kind::KeyDown:
            case InputStep::Kind::KeyUp: {
                PandaUI::KeyEvent event = makeEvent<PandaUI::KeyEvent>(step);
                event.key = step.key;
                if (step.kind == InputStep::Kind::KeyDown) {
                    context.handleKeyDown(event);
                } else {
                    context.handleKeyUp(event);
                }
                break;
            }
            case InputStep::Kind::Text: {
                PandaUI::TextInputEvent event;
                event.codepoint = step.codepoint;
                context.handleTextInput(event);
                break;
            }
            case InputStep::Kind::Drop:
                editor.dropFiles(step.files, step.position); // as a drop of the window: EditorLayer::onEvent
                break;
            case InputStep::Kind::Idle: break;
        }
    }

} // namespace

PandaUI::Context &inputContext(EditorLayer &editor) {
    PandaUI::Context *second = editor.ui().auxiliaryContext();
    return second != nullptr ? *second : editor.ui().context();
}

Fern::Window *inputWindow(EditorLayer &editor) {
    Fern::Window *second = editor.ui().auxiliaryWindow();
    return second != nullptr ? second : editor.window();
}

Mcp::PendingResult playInput(EditorLayer &editor, std::vector<InputStep> steps) {
    struct Playing {
        std::vector<InputStep> steps;
        size_t next = 0;
        double started = 0.0;
    };
    auto playing = std::make_shared<Playing>();
    playing->steps = std::move(steps);
    // The real mouse steps aside for the gesture and comes back when the call is over — however
    // it ends: a client that went away mid-gesture drops the pending answer, and the guard with it.
    EditorUI *ui = &editor.ui();
    ui->setPointerOverridden(true);
    std::shared_ptr<void> release(nullptr, [ui](void *) { ui->setPointerOverridden(false); });
    return [&editor, playing, release]() -> std::optional<Mcp::ToolResult> {
        if (playing->next >= playing->steps.size()) {
            editor.ui().setPointerOverridden(false);
            return underPointer(inputContext(editor));
        }
        // A step is a frame, and the moments of the steps are those of a hand — a sixtieth of a
        // second apart — however long the frames take: a double click is one under any load.
        if (playing->next == 0) { playing->started = nowSeconds(); }
        const double timestamp = playing->started + static_cast<double>(playing->next) / 60.0;
        // Nobody is at the screen: what the input sets off asks no native dialog.
        SystemTools::Unattended unattended;
        playStep(editor, playing->steps[playing->next++], timestamp);
        return std::nullopt;
    };
}

} // namespace Panda::McpTools
