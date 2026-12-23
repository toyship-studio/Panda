// The host of a screen written in Swift (Screen.swift), on GLFW and OpenGL 3.3.
//
//     PandaUIHelloSwift [--check <folder>]
//
// The host is what owns the window: it opens it, loads the fonts, runs the loop — and takes the
// root view from the other language. That is all a host of an interface in another language
// does, whatever it is: this program, a game built with the SDK of the engine, the shell of an
// operating system.
//
// --check runs the screen in a window nobody sees, presses its button and writes three pictures
// into the folder (before the press, in the middle of the turn, after it), then closes a second
// window in the middle of a turn. What happened is printed line by line: the lines of this
// program begin with "check:", the lines of the screen with "HelloScreen:".

#include <CPandaUI/Host.hpp>
#include <PandaUI/Elements/Label.hpp>
#include <PandaUI/Runtime/Window.hpp>
#include <PandaUIGlfwOpenGL/Application.hpp>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>

// Screen.swift: makeHelloScreen(), under the name CMakeLists.txt gave it. The reference it
// returns is the caller's.
extern "C" PUView *hello_swift_make_screen(void);

namespace {

using namespace PandaUI;

const std::filesystem::path FONTS = PANDAUI_EXAMPLE_FONTS;

// The root view of a window is taken from Swift: the reference becomes the view of the library —
// the same object, with everything the Swift code attached to it — and is released, as the
// window holds the view from now on.
void showScreen(Window window) {
    PUView *root = hello_swift_make_screen();
    window.setRootView(CPandaUI::view(root));
    pandaui_view_release(root);
}

// MARK: - The check

View *find(View &view, const std::string &id) {
    if (view.getAccessibilityId() == id) { return &view; }
    for (const std::shared_ptr<View> &subview : view.getSubviews()) {
        if (View *found = find(*subview, id)) { return found; }
    }
    return nullptr;
}

void say(const std::string &line) {
    std::printf("check: %s\n", line.c_str());
    std::fflush(stdout);
}

// The picture as a PPM: a format with nothing to it, which every viewer and converter reads.
bool writePicture(const std::filesystem::path &file, const GlfwOpenGL::Application::Picture &picture) {
    if (picture.rgba.empty()) { return false; }
    std::ofstream stream(file, std::ios::binary);
    stream << "P6\n" << picture.width << " " << picture.height << "\n255\n";
    for (size_t pixel = 0; pixel + 3 < picture.rgba.size(); pixel += 4) {
        stream.write(reinterpret_cast<const char *>(&picture.rgba[pixel]), 3);
    }
    return stream.good();
}

// A press and a release of the main button in the middle of the view.
bool click(Window window, View &root, const std::string &id) {
    View *view = find(root, id);
    if (view == nullptr) { return false; }
    const Rect frame = view->convertToWindow(view->getWorldFrame());
    Event event;
    event.window = window.getHandle();
    event.pointer.button = PointerButton::Left;
    event.pointer.position = Point(frame.origin.x + frame.size.width / 2.f, frame.origin.y + frame.size.height / 2.f);
    event.type = EventType::PointerMove;
    window.handleEvent(event);
    event.type = EventType::PointerDown;
    window.handleEvent(event);
    event.type = EventType::PointerUp;
    window.handleEvent(event);
    return true;
}

std::string labelText(View &root) {
    Label *label = dynamic_cast<Label *>(find(root, "hello.label"));
    return label != nullptr ? label->getText() : std::string("<no label>");
}

int check(GlfwOpenGL::Application &application, const std::filesystem::path &folder) {
    std::error_code error;
    std::filesystem::create_directories(folder, error);
    Window window = Window::main();
    std::shared_ptr<View> root = window.context().getRootView();
    if (root == nullptr) {
        say("failed: the window has no root view");
        return 1;
    }
    for (int frame = 0; frame < 5; ++frame) { application.frame(1.0 / 60.0); }
    say("before: \"" + labelText(*root) + "\"");
    // The other way round: the view of the window as a reference another language may hold. It
    // is one more owner of the same object, and the object has one owner fewer when it is released.
    const long owners = root.use_count();
    PUView *reference = CPandaUI::reference(root);
    const bool sameView = CPandaUI::view(reference) == root;
    const bool oneMoreOwner = root.use_count() == owners + 1;
    const std::string className = pandaui_view_class_name(reference);
    pandaui_view_release(reference);
    const bool same = sameView && oneMoreOwner && root.use_count() == owners;
    say("the root as a reference: " + className + (same ? ", the same object" : ", NOT the same object"));
    if (!writePicture(folder / "1-before.ppm", application.capture())) {
        say("failed: no picture");
        return 1;
    }

    if (!click(window, *root, "hello.button")) {
        say("failed: the button was not found");
        return 1;
    }
    application.frame(1.0 / 60.0);
    say("pressed: \"" + labelText(*root) + "\"");
    // 0.3 of the 0.6 seconds the turn takes.
    for (int frame = 0; frame < 17; ++frame) { application.frame(1.0 / 60.0); }
    say("midway");
    writePicture(folder / "2-midway.ppm", application.capture());
    for (int frame = 0; frame < 40; ++frame) { application.frame(1.0 / 60.0); }
    say("after: \"" + labelText(*root) + "\"");
    writePicture(folder / "3-after.ppm", application.capture());

    // A window closed in the middle of a turn: its handlers go with it, and the completion of the
    // turn is released without having been called.
    Window second = Window::create({"Hello, Swift (closing)", 120.f, 120.f, 480.f, 320.f});
    if (!second.isValid()) {
        say("failed: the second window was not opened");
        return 1;
    }
    showScreen(second);
    for (int frame = 0; frame < 5; ++frame) { application.frame(1.0 / 60.0); }
    std::shared_ptr<View> secondRoot = second.context().getRootView();
    if (secondRoot == nullptr || !click(second, *secondRoot, "hello.button")) {
        say("failed: the button of the second window was not pressed");
        return 1;
    }
    for (int frame = 0; frame < 10; ++frame) { application.frame(1.0 / 60.0); }
    say("second window pressed: \"" + labelText(*secondRoot) + "\"");
    secondRoot.reset();
    say("second window closing");
    second.close();
    application.frame(1.0 / 60.0);
    say("second window closed");

    root.reset();
    say("done");
    return 0;
}

} // namespace

int main(int argc, char **argv) {
    std::filesystem::path checkFolder;
    for (int index = 1; index < argc; ++index) {
        const std::string argument = argv[index];
        if (argument == "--check" && index + 1 < argc) {
            checkFolder = argv[++index];
        } else {
            std::fprintf(stderr, "usage: PandaUIHelloSwift [--check <folder>]\n");
            return 2;
        }
    }
    const bool checking = !checkFolder.empty();

    GlfwOpenGL::Application application;
    GlfwOpenGL::Application::Options options;
    options.title = "Hello, Swift";
    options.width = 640;
    options.height = 420;
    options.visible = !checking;
    options.vsync = !checking;
    if (!application.init(options)) { return 1; }
    application.loadFont(FONTS / "Inter" / "InterDisplay-Regular.ttf", FontWeight::Regular);
    application.loadFont(FONTS / "Inter" / "InterDisplay-Medium.ttf", FontWeight::Medium);
    application.loadFont(FONTS / "Inter" / "InterDisplay-Bold.ttf", FontWeight::Bold);

    showScreen(Window::main());
    return checking ? check(application, checkFolder) : application.run();
}
