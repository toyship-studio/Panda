# Foundation

Foundation is the bottom layer of the Panda engine: the small things every other library of it
stands on, with no dependency but the C++ standard library and the threads of the system.

Foundation is a library of its own — a target and a namespace `Foundation` — that lives in the
folder of [Fern](../Readme.md), the lowest library that needs it, and has no repository of its
own: whoever takes Fern has it too.

## What is in it

- **Logging** (`Logger.hpp`): one line per call with the time and the level, colored where the
  terminal can; thread safe. `LOG_INFO`, `LOG_WARN`, `LOG_ERROR`, `LOG_CRITICAL` take a `printf`
  format.
- **Asserts** (`Assert.hpp`): `PND_ASSERT`, `PND_ASSERT_F`, `PND_STATIC_ASSERT` — a failed check
  is logged before it stops the program.
- **The allocator and the memory blob** (`Allocator.hpp`, `Memory.hpp`): one replaceable
  allocator behind `F_ALLOC` / `F_NEW` / `F_DELETE`, and `Memory` — a block of bytes that knows how
  it is released, the way data is handed to another thread.
- **The profiler** (`Profile.hpp`): RAII scopes that add up per thread and a snapshot per frame.
- **The platform and the graphics API** (`PlatformDetection.hpp`, `GraphicsAPI.hpp`): the
  `PLATFORM_*` macros from what the compiler says, and the conventions of the graphics APIs — the
  depth range, where a texture begins — in one table.
- **A command buffer** (`CommandBuffer.hpp`): typed commands written by one thread and read by
  another.
- **A semaphore and thread names** (`Semaphore.hpp`, `Thread.hpp`): the two things `std::thread`
  does not give on every platform. A semaphore belongs to its process: the system is never told
  its name, so programs running side by side do not meet in it.
- **SHA-256** (`Hash/Sha256.hpp`): incremental, so a download is hashed while it is written.
- **A file reader** (`IO/FileStreamReader.hpp`), `DEFER` (`Defer.hpp`) and `RevisionWatcher`
  (`RevisionWatcher.hpp`: "did the model change since I last looked").

```cpp
#include <Foundation/Foundation.hpp>
#include <Foundation/Hash/Sha256.hpp>

int main() {
    const char text[] = "panda";
    const Foundation::Sha256Digest digest = Foundation::Sha256::of(text, sizeof(text) - 1);
    LOG_INFO("sha256 of %s is %s", text, digest.toHex().c_str());
    return 0;
}
```

## Building

Foundation needs CMake 3.22 or newer and a C++17 compiler; it builds on macOS, Windows, Linux
and iOS.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

A project that has Fern has the `Foundation` target already; one that wants Foundation without
the windows adds this folder alone (`add_subdirectory(Fern/Foundation)`) and links the target.

## License

Foundation is licensed under the MIT License, the license of the folder it lives in:
[LICENSE.txt](../LICENSE.txt).
