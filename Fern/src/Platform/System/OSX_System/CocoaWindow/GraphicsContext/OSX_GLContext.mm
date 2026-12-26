#import "OSX_GLContext.h"

#import <Foundation/Logger.hpp>
#import <Cocoa/Cocoa.h>
#import <OpenGL/OpenGL.h>

typedef void (*glproc)(void);

static CFBundleRef s_framework;

static glproc loadFrameworkSymbol(const char* procname) {
    CFStringRef symbolName = CFStringCreateWithCString(kCFAllocatorDefault,
                                                       procname,
                                                       kCFStringEncodingASCII);
    glproc symbol = (glproc) CFBundleGetFunctionPointerForName(s_framework, symbolName);
    CFRelease(symbolName);
    return symbol;
}

OSX_GLContext::OSX_GLContext(NSView* view, NSOpenGLContext *shareContext)
    : m_context(nil)
    , m_view(view) {
    if(s_framework == NULL) {
        s_framework = CFBundleGetBundleWithIdentifier(CFSTR("com.apple.opengl"));
        if (s_framework == NULL) {
            LOG_CRITICAL("OPENGL: Failed to locate the OpenGL framework");
            return;
        }
    }

    NSOpenGLPixelFormatAttribute attributes[] = {
        NSOpenGLPFADoubleBuffer,
        NSOpenGLPFADepthSize, 24,
        NSOpenGLPFAAccelerated,
        NSOpenGLPFAClosestPolicy,
#if __ENVIRONMENT_MAC_OS_X_VERSION_MIN_REQUIRED__ >= 101000
        NSOpenGLPFAOpenGLProfile, NSOpenGLProfileVersion4_1Core,
#else
        NSOpenGLPFAOpenGLProfile, NSOpenGLProfileVersion3_2Core,
#endif
        0
    };

    NSOpenGLPixelFormat* pixelFormat =
        [[NSOpenGLPixelFormat alloc] initWithAttributes:attributes];
    if (pixelFormat == nil) {
        LOG_CRITICAL("Failed to find a suitable pixel format");
        return;
    }
    m_context = [[NSOpenGLContext alloc] initWithFormat:pixelFormat
                                         shareContext:shareContext];
    [pixelFormat release];
    if(m_context == nil) {
        LOG_CRITICAL("OPENGL: Failed to create the context");
        return;
    }
    [view setWantsBestResolutionOpenGLSurface:YES];
    [m_context setView: view];
    readFrameBufferSize();
    // Enable v-sync
    int interval = 1;
    [m_context setValues:&interval forParameter:NSOpenGLContextParameterSwapInterval];
    [m_context makeCurrentContext];
}

OSX_GLContext::~OSX_GLContext() {
    if (m_context == nil) { return; }
    [m_context clearDrawable];
    [m_context release];
    m_context = nil;
}

void OSX_GLContext::lockDrawingContext() {
    if (m_context == nil) { return; }
    m_mutex.lock();
    CGLLockContext([m_context CGLContextObj]);
}

void OSX_GLContext::unlockDrawingContext() {
    if (m_context == nil) { return; }
    CGLUnlockContext([m_context CGLContextObj]);
    m_mutex.unlock();
}

void OSX_GLContext::setCurrent() {
    [m_context makeCurrentContext];
}

void OSX_GLContext::releaseDrawingContext() {
    [NSOpenGLContext clearCurrentContext];
}

void OSX_GLContext::swapBuffers() {
    @autoreleasepool { [m_context flushBuffer]; }
}

void OSX_GLContext::update() {
    if (m_context == nil) { return; }
    if (![NSThread isMainThread]) { return; }
    lockDrawingContext();
    @autoreleasepool {
        [m_context update];
        readFrameBufferSize();
    }
    unlockDrawingContext();
}

void OSX_GLContext::readFrameBufferSize() {
    // The surface is made in pixels (wantsBestResolutionOpenGLSurface), not in the points of the
    // view, and it follows the view when the context is told to: here and nowhere else.
    const NSSize size = [m_view convertSizeToBacking:m_view.bounds.size];
    m_frameBufferSize.set(static_cast<int>(size.width), static_cast<int>(size.height));
}

uint32_t OSX_GLContext::getDefaultFrameBufferId() {
    return 0;
}

Fern::Size OSX_GLContext::getDefaultFrameBufferSize() {
    return m_frameBufferSize.get();
}

void *OSX_GLContext::getProcAddress(const char *name) {
    return s_framework ? (void *)loadFrameworkSymbol(name) : nullptr;
}

NSOpenGLContext *OSX_GLContext::getNativeContext() {
    return m_context;
}
