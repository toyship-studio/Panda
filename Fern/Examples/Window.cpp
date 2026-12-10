// A window of the system and what it reports: its size, the keys, the text typed, the pointer,
// the files dropped on it.
//
//     FernWindowExample
//
// Fern draws nothing: a renderer takes the graphics context of the window
// (Window::getDrawingContext; Miren does) — here the window stays as the system made it.

#include <Fern/Events/KeyEvents.hpp>
#include <Fern/Events/MouseEvents.hpp>
#include <Fern/Events/WindowEvents.hpp>
#include <Fern/Fern.hpp>

#include <cstdio>
#include <string>

int main() {
    Fern::initialize();
    Fern::Window *window =
        Fern::createWindow("Fern", Fern::Rect(120, 120, 720, 440), Fern::WindowState::WindowStateNormal);
    const Fern::Size size = window->getSize();
    std::printf("A window of %.0f x %.0f points. Escape closes it.\n", size.width, size.height);

    bool open = true;
    while (open) {
        // The loop sleeps until the system has something to say, then takes all of it.
        Fern::waitEvents(1.0);
        Fern::EventQueue *queue = Fern::getEventQueue();
        while (Fern::Event *event = queue->poll()) {
            switch (event->type) {
                case Fern::EventType::WindowCloseRequest:
                case Fern::EventType::QuitRequest:
                    open = false;
                    break;
                case Fern::EventType::WindowResize: {
                    const auto *resize = static_cast<const Fern::WindowResizeEvent *>(event);
                    std::printf("resized to %u x %u\n", unsigned(resize->getWidth()), unsigned(resize->getHeight()));
                    break;
                }
                case Fern::EventType::WindowFocus:
                    std::printf("has the keyboard\n");
                    break;
                case Fern::EventType::WindowLostFocus:
                    std::printf("lost the keyboard\n");
                    break;
                case Fern::EventType::KeyPressed: {
                    const auto *key = static_cast<const Fern::KeyPressedEvent *>(event);
                    std::printf("key %d%s\n", int(key->key), key->isRepeat ? " (held)" : "");
                    if (key->key == Fern::Key::KEY_ESCAPE) { open = false; }
                    break;
                }
                case Fern::EventType::InputCharacter: {
                    const auto *input = static_cast<const Fern::CharacterInputEvent *>(event);
                    std::printf("character U+%04X\n", unsigned(input->c));
                    break;
                }
                case Fern::EventType::MouseButtonPressed: {
                    const auto *button = static_cast<const Fern::MouseKeyEvent *>(event);
                    const Fern::Vec2 at = window->getCursorPosition();
                    std::printf("button %d at %.0f, %.0f\n", int(button->button), at.x, at.y);
                    break;
                }
                case Fern::EventType::MouseScrolled: {
                    const auto *scroll = static_cast<const Fern::MouseScrolledEvent *>(event);
                    std::printf("scrolled by %.2f, %.2f%s\n", scroll->xoffset, scroll->yoffset,
                                scroll->isTrackpad ? " (a trackpad)" : "");
                    break;
                }
                case Fern::EventType::FilesDropped: {
                    const auto *drop = static_cast<const Fern::FilesDroppedEvent *>(event);
                    for (const std::string &path : queue->droppedFiles(*drop)) { std::printf("dropped %s\n", path.c_str()); }
                    break;
                }
                default:
                    break;
            }
        }
        // The events are the queue's until here.
        queue->reset();
        std::fflush(stdout);
    }

    Fern::disposeWindow(window);
    Fern::terminate();
    return 0;
}
