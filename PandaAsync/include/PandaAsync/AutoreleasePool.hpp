#pragma once

namespace PandaAsync {

// `@autoreleasepool` for code that is not Objective-C: what the frameworks of Apple hand out inside
// the scope, and nobody keeps, is let go at its end. On the other systems it does nothing.
//
// A loop of ours has one around every turn: a frame, a job, a request. The system makes them for its
// own loops only, and what is handed out with no pool around stays as long as the thread runs.
class AutoreleasePool {
public:
    AutoreleasePool();
    ~AutoreleasePool();

    AutoreleasePool(const AutoreleasePool &) = delete;
    AutoreleasePool &operator=(const AutoreleasePool &) = delete;

private:
    void *m_pool;
};

} // namespace PandaAsync
