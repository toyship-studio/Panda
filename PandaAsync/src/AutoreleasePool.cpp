#include <PandaAsync/AutoreleasePool.hpp>

#if defined(__APPLE__)
// What `@autoreleasepool` is compiled to: two calls of the runtime of Objective-C.
extern "C" void *objc_autoreleasePoolPush();
extern "C" void objc_autoreleasePoolPop(void *pool);
#else
static void *objc_autoreleasePoolPush() {
    return nullptr;
}
static void objc_autoreleasePoolPop(void *) {}
#endif

namespace PandaAsync {

AutoreleasePool::AutoreleasePool()
    : m_pool(objc_autoreleasePoolPush()) {}

AutoreleasePool::~AutoreleasePool() {
    objc_autoreleasePoolPop(m_pool);
}

} // namespace PandaAsync
