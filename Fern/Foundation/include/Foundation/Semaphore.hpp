#pragma once

#include <cstddef>
#include <cstdint>

namespace Foundation {

// A counting semaphore of the system: post() adds to its count, wait() takes one from it and
// sleeps while there is nothing to take. It belongs to the process that made it: the system is
// never told the name, so two semaphores of one name — in one process or in two — are two
// semaphores.
class Semaphore {
public:
    // `name` says what the semaphore is for at the place that makes it; nothing reads it.
    Semaphore(const char *name);
    ~Semaphore();
    // One object of the system: it is not copied and does not move.
    Semaphore(const Semaphore &) = delete;
    Semaphore &operator=(const Semaphore &) = delete;

    void post(uint32_t _count = 1);
    // Negative: waits for as long as it takes. Otherwise waits that many milliseconds at most
    // and returns false when they are over with nothing taken.
    bool wait(int32_t _msecs = -1);

private:
    // The semaphore of the system, or the handle of it. Aligned for whatever the system keeps
    // here: Semaphore.cpp checks that it fits.
    alignas(std::max_align_t) uint8_t m_internal[128];
};

} // namespace Foundation
