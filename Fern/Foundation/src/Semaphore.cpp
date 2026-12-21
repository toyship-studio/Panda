#include "Foundation/PlatformDetection.hpp"
#include "Foundation/Foundation.hpp"

#include "Foundation/Semaphore.hpp"

#if defined(PLATFORM_MACOS) || defined(PLATFORM_IOS)
#    include <dispatch/dispatch.h>
#elif defined(PLATFORM_POSIX)
#    include <cerrno>
#    include <semaphore.h>
#    include <time.h>
#elif defined(PLATFORM_WINDOWS)
#    include <windows.h>
#    include <limits.h>
#endif

namespace Foundation {

struct SemaphoreInternal {
#if defined(PLATFORM_MACOS) || defined(PLATFORM_IOS)
    dispatch_semaphore_t m_handle;
#elif defined(PLATFORM_POSIX)
    sem_t m_sem;
#elif defined(PLATFORM_WINDOWS)
    HANDLE m_handle;
#endif
};

// The bytes of the object are where the system's semaphore lives (the POSIX one sleeps and wakes
// by its own address), so they have to hold it and to be aligned for it.
PND_STATIC_ASSERT(sizeof(SemaphoreInternal) <= sizeof(Semaphore), "The semaphore of the system does not fit");
PND_STATIC_ASSERT(alignof(SemaphoreInternal) <= alignof(Semaphore), "The semaphore of the system is misaligned");

#if defined(PLATFORM_MACOS) || defined(PLATFORM_IOS)

Semaphore::Semaphore(const char *) {
    SemaphoreInternal *si = (SemaphoreInternal *)m_internal;
    si->m_handle = dispatch_semaphore_create(0);
    PND_ASSERT(NULL != si->m_handle, "dispatch_semaphore_create failed.");
}

Semaphore::~Semaphore() {
    SemaphoreInternal *si = (SemaphoreInternal *)m_internal;
    dispatch_release(si->m_handle);
}

void Semaphore::post(uint32_t _count) {
    SemaphoreInternal *si = (SemaphoreInternal *)m_internal;

    for (uint32_t ii = 0; ii < _count; ++ii) {
        dispatch_semaphore_signal(si->m_handle);
    }
}

bool Semaphore::wait(int32_t _msecs) {
    SemaphoreInternal *si = (SemaphoreInternal *)m_internal;

    dispatch_time_t dt =
        0 > _msecs ? DISPATCH_TIME_FOREVER : dispatch_time(DISPATCH_TIME_NOW, int64_t(_msecs) * 1000000);
    return !dispatch_semaphore_wait(si->m_handle, dt);
}

#elif defined(PLATFORM_POSIX)

// An unnamed semaphore, in the memory of the object. A named one (sem_open) is an object of the
// whole machine, the same for every process that asks by the name: programs of the engine running
// side by side would wake each other's threads through it.
Semaphore::Semaphore(const char *) {
    SemaphoreInternal *si = (SemaphoreInternal *)m_internal;

    int result = sem_init(&si->m_sem, 0, 0);
    PND_ASSERT_F(0 == result, "sem_init: errno %d", errno);
}

Semaphore::~Semaphore() {
    SemaphoreInternal *si = (SemaphoreInternal *)m_internal;

    int result = sem_destroy(&si->m_sem);
    PND_ASSERT_F(0 == result, "sem_destroy: errno %d", errno);
}

void Semaphore::post(uint32_t _count) {
    SemaphoreInternal *si = (SemaphoreInternal *)m_internal;

    for (uint32_t ii = 0; ii < _count; ++ii) {
        int result = sem_post(&si->m_sem);
        PND_ASSERT_F(0 == result, "sem_post: errno %d", errno);
    }
}

bool Semaphore::wait(int32_t _msecs) {
    SemaphoreInternal *si = (SemaphoreInternal *)m_internal;

    // A signal the thread handles ends the call of the system, not the wait: EINTR asks again.
    int result;
    if (0 > _msecs) {
        do {
            result = sem_wait(&si->m_sem);
        } while (-1 == result && EINTR == errno);
        PND_ASSERT_F(0 == result, "sem_wait: errno %d", errno);
        return 0 == result;
    }

    // sem_timedwait is given the moment to give up at, by the wall clock.
    timespec until;
    clock_gettime(CLOCK_REALTIME, &until);
    until.tv_sec += _msecs / 1000;
    until.tv_nsec += long(_msecs % 1000) * 1000000L;
    if (until.tv_nsec >= 1000000000L) {
        until.tv_sec += 1;
        until.tv_nsec -= 1000000000L;
    }
    do {
        result = sem_timedwait(&si->m_sem, &until);
    } while (-1 == result && EINTR == errno);
    PND_ASSERT_F(0 == result || ETIMEDOUT == errno, "sem_timedwait: errno %d", errno);
    return 0 == result;
}

#elif defined(PLATFORM_WINDOWS)

Semaphore::Semaphore(const char *) {
    SemaphoreInternal *si = (SemaphoreInternal *)m_internal;

    si->m_handle = CreateSemaphoreExW(NULL, 0, LONG_MAX, NULL, 0, SEMAPHORE_ALL_ACCESS);
    PND_ASSERT(NULL != si->m_handle, "Failed to create Semaphore!");
}

Semaphore::~Semaphore() {
    SemaphoreInternal *si = (SemaphoreInternal *)m_internal;

    CloseHandle(si->m_handle);
}

void Semaphore::post(uint32_t _count) {
    SemaphoreInternal *si = (SemaphoreInternal *)m_internal;

    ReleaseSemaphore(si->m_handle, _count, NULL);
}

bool Semaphore::wait(int32_t _msecs) {
    SemaphoreInternal *si = (SemaphoreInternal *)m_internal;

    DWORD milliseconds = (0 > _msecs) ? INFINITE : _msecs;
    return WAIT_OBJECT_0 == WaitForSingleObjectEx(si->m_handle, milliseconds, FALSE);
}
#endif // PLATFORM_

} // namespace Foundation
