# Foundation

Foundation is the bottom layer of the Panda engine: the small things every other library of it
stands on, with no dependency but the C++ standard library and the threads of the system.

Foundation lives in the [Panda](https://github.com/toyship-studio/Panda) engine repository;
[toyship-studio/Foundation](https://github.com/toyship-studio/Foundation) is its read-only mirror.
Issues and pull requests go to the engine repository.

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
  does not give on every platform.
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

In another CMake project, add the folder or fetch the mirror and link the `Foundation` target:

```cmake
include(FetchContent)
FetchContent_Declare(Foundation GIT_REPOSITORY https://github.com/toyship-studio/Foundation.git GIT_TAG main)
FetchContent_MakeAvailable(Foundation)
target_link_libraries(MyApp PRIVATE Foundation)
```

## License

Foundation is licensed under the MIT License: [LICENSE.txt](LICENSE.txt).
