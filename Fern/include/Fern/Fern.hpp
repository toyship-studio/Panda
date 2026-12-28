#pragma once

#include <Foundation/IO/StreamReaderI.hpp>
#include <filesystem>

#include "Fern/Haptic.hpp"
#include "Fern/Window/Window.hpp"
#include "Fern/Window/Menu.hpp"
#include "Fern/Events/EventQueue.hpp"

namespace Fern {

using FrameCallback = void (*)(double deltaTime, void *userData);
using EventsCallback = void (*)(void *userData);

void initialize();
void terminate();
/// How the desktop tells the application's windows apart from others, set before the first window:
/// the X11 WM_CLASS (StartupWMClass of the .desktop entry) and the Wayland app id (the name of the
/// .desktop file without the extension), so the launcher groups the windows under the right icon.
/// Only Linux reads it; the other platforms take the identity from the bundle or the executable.
void setDesktopIdentity(const char *windowClass, const char *appId);
const char *getDesktopWindowClass(); // empty — not set
const char *getDesktopAppId();       // empty — not set
/// Nobody is at the machine for this run — a UI test, a picture made by a script, an application
/// driven through a server of its own. It must not interrupt who works at the machine, and they
/// must not reach it:
/// - the application starts behind the one the user works in: its window is shown and does not
///   take the keyboard;
/// - what the mouse, the keyboard and the touch screen of the machine do over its windows, and
///   the files dropped on them, is not its input: these events never reach the queue
///   (EventQueue). The windows still report their size, their focus, the commands of the menu
///   and a request to close. What drives the application comes from its own code.
/// Call before initialize().
void setUnattended(bool unattended);
bool isUnattended();
/// A message of the system with one button, shown until the user closes it: what an application
/// has to say when it cannot say it in a window of its own (a game whose data did not load).
/// Returns when the message is closed. On iOS, where nothing may hold the main thread, it returns
/// at once and the message stays over the application. On Linux a program of the desktop shows it
/// (zenity, kdialog or xmessage, the first that is there); without one the log alone has it.
void showAlert(const char *title, const char *message);
/// A short tap felt in the hand: the answer of a phone to what a finger did — a thing broken, a
/// choice made. iOS plays it on its motor (UIImpactFeedbackGenerator) and keeps to the switch of
/// the system haptics; a desktop has no motor in the hand, and nothing happens there.
void playHaptic(Haptic haptic);
/// The window is created with a context of the build's active graphics API
/// (Foundation::ACTIVE_GRAPHICS_API; selected by the PANDA_SHADER_BACKEND CMake option).
/// Never explicitly delete the window, use disposeWindow() instead.
Window *createWindow(
    const char *title,
    Rect rect,
    WindowState state,
    WindowType windowType = WindowType::Normal,
    WindowFlags flags = FERN_WINDOW_FLAGS_DEFAULT
);
void disposeWindow(Window *window);
/// A name drawn over the icon the desktop shows for the running application (macOS: the Dock
/// tile, through NSApplication.applicationIconImage), on a band whose color follows the name:
/// what tells two instances of one application apart. An empty name restores the plain icon.
/// The other platforms group the windows of an application under one icon and show the window
/// titles, so they do nothing here.
void setApplicationIconLabel(const char *label);
Vec2 getCursorPosition();
const char *getClipboardText();
void setClipboardText(const char *text);
void setCursorLocked(bool locked);
bool isCursorLocked();
void setCursor(Cursor cursor);
void pollEvents();
/// pollEvents that waits first: until an event of the system comes or `timeoutSeconds` pass,
/// whichever is sooner, then takes every event as pollEvents does. The loop of an application
/// with nothing to draw sleeps here instead of drawing — and wakes at once for a click.
void waitEvents(double timeoutSeconds);
/// Where the display drives the frames (iOS) the application has no loop of its own: it gives what
/// it does for a frame, and how it takes the events that wait in the queue. A frame takes them
/// too; `events` is asked when no frame will come any more — the application goes to the
/// background, where the system holds it and may end it without another word.
void setFrameCallback(FrameCallback frame, EventsCallback events, void *userData);
void clearFrameCallback();
void dispatchFrame(double deltaTime); // both are called by the platform
void dispatchEvents();
EventQueue *getEventQueue();
// The folder of the files that came with the application: the system says where it is
// (Contents/Resources, the bundle of a phone, next to the executable), unless the application
// keeps them in a folder of its own and says so.
const std::filesystem::path &getStaticResourcesPath();
void setStaticResourcesPath(const std::filesystem::path &path);
// Where an application keeps what it writes (Application Support / %APPDATA% / XDG data /
// Documents on iOS). It names the place: the folder is made by who has something to keep.
std::filesystem::path getPersistentDataPath(const char *appName);
Foundation::StreamReaderI *createStaticResourceReader(const std::filesystem::path &path);
void disposeResourceReader(Foundation::StreamReaderI *reader);

} // namespace Fern
