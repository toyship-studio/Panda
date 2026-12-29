# PandaAsync

PandaAsync is the background job scheduler of the Panda engine: a small worker pool over priority
queues, with completions that run on the main thread. It depends only on the C++ standard
library, and on macOS and iOS on the runtime of Objective-C.

PandaAsync lives in the [Panda](https://github.com/toyship-studio/Panda) engine repository;
[toyship-studio/PandaAsync](https://github.com/toyship-studio/PandaAsync) is its read-only mirror.
Issues and pull requests go to the engine repository.

## The model

A `Scheduler` owns a fixed pool of workers, sized to its purpose and not to the machine — several
schedulers live side by side. A job has two phases:

- **work** runs on a worker: pure computation, IO, decoding — plain data only;
- **complete** runs on the thread registered as the main one, when that thread calls
  `processCompletions()` — once a frame, within a budget of count and time.

Cancellation is cooperative: the work polls `Context::isCanceled()`, and a canceled job never
runs its completion. Jobs can be canceled one by one, by group, or all at once; `post()` queues a
completion alone, for work done on a thread the scheduler does not own.

On macOS and iOS every job runs in an autorelease pool of its own. A loop of your own needs one around
every turn as well: `AutoreleasePool` (`PandaAsync/AutoreleasePool.hpp`) is `@autoreleasepool` for C++,
and does nothing on the other systems.

```cpp
#include <PandaAsync/PandaAsync.hpp>

PandaAsync::SchedulerDesc desc;
desc.workerCount = 2;
desc.name = "assets";
PandaAsync::Scheduler scheduler(desc);
scheduler.registerMainThread();

scheduler.submit<Image>(
    PandaAsync::JobDesc{"decode"},
    [path](PandaAsync::Context &context) { return decode(path, context); }, // a worker
    [this](Image &&image) { show(std::move(image)); }                       // the main thread
);

// Once a frame, on the main thread:
scheduler.processCompletions();
```

## Building

PandaAsync needs CMake 3.22 or newer and a C++17 compiler. The smoke test comes with the folder:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
./build/Smoke/PandaAsyncSmoke
```

In another CMake project, add the folder or fetch the mirror and link the `PandaAsync` target:

```cmake
include(FetchContent)
FetchContent_Declare(PandaAsync GIT_REPOSITORY https://github.com/toyship-studio/PandaAsync.git GIT_TAG main)
FetchContent_MakeAvailable(PandaAsync)
target_link_libraries(MyApp PRIVATE PandaAsync)
```

## Smoke test

`Smoke/Main.cpp` checks the two phases, the completion on the main thread, the budget, and the
cancellation of a job, of a group and at shutdown; it returns a non-zero exit code on failure.

```sh
./scripts/panda_async_run_smoke.sh   # in the Panda engine tree
./build/Smoke/PandaAsyncSmoke        # in a build of this folder alone
```

## License

PandaAsync is licensed under the MIT License: [LICENSE.txt](LICENSE.txt).
