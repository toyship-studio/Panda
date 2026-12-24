# Fern

Fern is the platform library of the Panda engine: the windows of the system and their events, the
graphics context a renderer draws into, the network, and the files — one API in C++20 over macOS,
iOS, Windows and Linux. It draws nothing itself and knows nothing of a renderer: a program takes
the context of a window and draws with what it likes.

Fern lives in the [Panda](https://github.com/toyship-studio/Panda) engine repository;
[toyship-studio/Fern](https://github.com/toyship-studio/Fern) is its read-only mirror. Issues and
pull requests go to the engine repository.

## What is in it

- **Windows** (`Fern/Fern.hpp`, `Fern/Window`): native ones — Cocoa on macOS, UIKit on iOS, Win32
  on Windows; GLFW on Linux. Normal, modal and popup windows, their state and size, the scale and
  the safe area of the display, the native menu bar, the cursor, the clipboard, a progress bar in
  the task bar of Windows, an alert of the system, the haptic tap of a phone.
- **A graphics context per window** (`Fern/GraphicsContext`): Metal on macOS and iOS, Direct3D 11
  on Windows, OpenGL on every desktop and OpenGL ES on iOS — one of them for a build, chosen when
  it is configured. A renderer gets the native device, the back buffer and the loader of the
  OpenGL functions from it, and of an OpenGL context the size of its back buffer in pixels —
  asked on the thread that draws, where the window system is not to be asked.
- **Events** (`Fern/Events`): a queue the program drains once a frame — keys with their modifiers,
  typed characters, the mouse, the wheel, the swipe and the pinch of a trackpad, touches with a
  stable id per finger, files dropped from the file manager, menu commands, focus, minimizing,
  the close and quit requests. Each carries the moment it happened (`Event::time`), whatever
  time the program took to come to it. `waitEvents` lets a program with nothing to draw sleep.
- **Network** (`Fern/Net`): an HTTP client on the stack of the system (NSURLSession, WinHTTP,
  libcurl) with downloads into a file that are resumed and checked by size and SHA-256; UDP and
  TCP sockets that never block; services of the local network (Bonjour on Apple systems, a UDP
  broadcast elsewhere). An answer comes back on the thread that asked, through a
  [PandaAsync](https://github.com/toyship-studio/PandaAsync) scheduler.
- **Files** (`Fern/Files`): a file written whole or not at all, a watch over files and folders
  (FSEvents, ReadDirectoryChangesW, inotify, or a scan), a lock of a file the system lets go when
  the process ends.
- **Fonts** (`Fern/Fonts`): the faces installed on the machine, by family and weight.
- **Places**: the resources packed with the application and the folder where it keeps what it
  writes.

## A window and its events

```cpp
#include <Fern/Events/KeyEvents.hpp>
#include <Fern/Fern.hpp>

int main() {
    Fern::initialize();
    Fern::Window *window =
        Fern::createWindow("Fern", Fern::Rect(120, 120, 720, 440), Fern::WindowState::WindowStateNormal);

    bool open = true;
    while (open) {
        Fern::waitEvents(1.0); // or pollEvents() in a loop that draws
        Fern::EventQueue *queue = Fern::getEventQueue();
        while (Fern::Event *event = queue->poll()) {
            if (event->type == Fern::EventType::WindowCloseRequest) { open = false; }
            if (event->type == Fern::EventType::KeyPressed) {
                const auto *key = static_cast<const Fern::KeyPressedEvent *>(event);
                if (key->key == Fern::Key::KEY_ESCAPE) { open = false; }
            }
        }
        queue->reset();
        // A renderer draws here, into window->getDrawingContext().
    }

    Fern::disposeWindow(window);
    Fern::terminate();
}
```

[Miren](https://github.com/toyship-studio/Miren) is the renderer made for these contexts.

## Building

Fern needs CMake 3.22 or newer and a C++20 compiler. The folder builds on its own:
[Foundation](Foundation), the base it stands on, is a folder of it, its neighbour
[PandaAsync](https://github.com/toyship-studio/PandaAsync) is fetched from its mirror when it is
configured, and GLFW from its repository on Linux. Linux also needs the development packages of
X11, OpenGL and libcurl (Debian and Ubuntu: `libx11-dev libxrandr-dev libxinerama-dev
libxcursor-dev libxi-dev libxext-dev libgl1-mesa-dev libcurl4-openssl-dev`).

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
./build/Examples/FernWindowExample
```

In another CMake project, add the folder or fetch the mirror and link the `Fern` target:

```cmake
include(FetchContent)
FetchContent_Declare(Fern GIT_REPOSITORY https://github.com/toyship-studio/Fern.git GIT_TAG main)
FetchContent_MakeAvailable(Fern)
target_link_libraries(MyApp PRIVATE Fern)
```

| Option | What it does | Default |
| --- | --- | --- |
| `FERN_GRAPHICS_API` | The API of the window contexts: `Metal`, `D3D11` or `OpenGL` | the native one: Metal on Apple systems, D3D11 on Windows, OpenGL on Linux |
| `FERN_BUILD_EXAMPLES` | Builds `Examples/` | on when the folder is the top-level project |
| `FERN_BUILD_SMOKE` | Builds the smoke tests of `Smoke/` | on when the folder is the top-level project |
| `PANDA_MIRROR_REF` | The branch or tag of the neighbour mirror | `main` |

The API is one for the whole build: the target carries it as a compile definition, and
`Foundation::ACTIVE_GRAPHICS_API` says it to the code built on Fern. A project that already has
the targets `Foundation`, `PandaAsync` or `glfw` keeps its own.

## Examples

- [Window.cpp](Examples/Window.cpp): a window and everything it reports.
- [Http.cpp](Examples/Http.cpp): a request over HTTP, answered on the thread that asked.
- [Watch.cpp](Examples/Watch.cpp): a watch over a folder and a file written atomically.

## Smoke tests

`FernFilesSmoke` checks the atomic write, the watch with both of its backends and the lock, in a
folder of its own in the temporary one; `FernNetSmoke` checks HTTP and the sockets against a
loopback server inside the test. Both return non-zero on a failure:

```sh
./build/FernFilesSmoke
./build/FernNetSmoke
```

## License

Fern is licensed under the MIT License: [LICENSE.txt](LICENSE.txt). GLFW, which it builds on
Linux, is under the zlib license and is fetched, not kept in the folder.
