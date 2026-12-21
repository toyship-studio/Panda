#pragma once

#import "Fern/GraphicsContext/FrameBufferSize.hpp"
#import "Fern/GraphicsContext/GraphicsContext.hpp"
#import <Cocoa/Cocoa.h>

#include <mutex>

class OSX_GLContext final : public Fern::GraphicsContext {
public:
    OSX_GLContext(NSView *view, NSOpenGLContext *shareContext = nil);
    ~OSX_GLContext() override;
    void lockDrawingContext() override;
    void unlockDrawingContext() override;
    void setCurrent() override;
    void releaseDrawingContext() override;
    void swapBuffers() override;
    void update() override;
    uint32_t getDefaultFrameBufferId() override;
    Fern::Size getDefaultFrameBufferSize() override;
    void *getProcAddress(const char *name) override;
    NSOpenGLContext *getNativeContext();

private:
    // The size the surface of the context has now, read from its view. On the main thread, where
    // the surface is made and remade: the constructor and update().
    void readFrameBufferSize();

    NSOpenGLContext *m_context;
    NSView *m_view;
    std::mutex m_mutex;
    Fern::FrameBufferSize m_frameBufferSize;
};
