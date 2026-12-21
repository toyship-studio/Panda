#pragma once

#include "Fern/Base/Base.hpp"

#include <cstdint>

namespace Fern {
class GraphicsContext {
public:
    virtual ~GraphicsContext() = default;
    virtual void lockDrawingContext() {}
    virtual void unlockDrawingContext() {}
    // Activates the drawing context.
    virtual void setCurrent() = 0;
    // Release the drawing context of the calling thread.
    virtual void releaseDrawingContext() = 0;
    virtual void swapBuffers() = 0;
    virtual void update() = 0;
    virtual uint32_t getDefaultFrameBufferId() = 0;
    // GL contexts: the size of the default framebuffer — the back buffer of the window — in
    // pixels: what a view that names no viewport covers. The renderer asks on its own thread
    // while it draws, so the answer never needs the thread of the window: it is what the context
    // keeps, or what the system tells any thread. The explicit-API backends (D3D11, Metal) keep
    // the default: their renderers read the size from the back buffer they are given.
    virtual Size getDefaultFrameBufferSize() {
        return {};
    }
    // GL contexts: the address of an OpenGL function of this context's implementation, for the
    // loader of the renderer (Miren loads glad once, with the context current on its thread). The
    // window library creates contexts and knows their loader; the renderer is the one that calls
    // GL. The explicit-API backends (D3D11, Metal) keep the default.
    virtual void *getProcAddress(const char *name) {
        (void)name;
        return nullptr;
    }
    // Native handles of explicit-API backends (D3D11/Metal); GL backends keep the
    // defaults. The active API is a build-time constant (Foundation::GraphicsAPI).
    // Metal mapping: nativeDevice=MTLDevice, nativeDeviceContext=MTLCommandQueue,
    // nativeBackBufferRTV=current drawable texture (acquires the frame's drawable),
    // nativeDepthStencilView=context-owned depth texture.
    virtual void *nativeDevice() {
        return nullptr;
    }
    virtual void *nativeDeviceContext() {
        return nullptr;
    }
    virtual void *nativeBackBufferRTV() {
        return nullptr;
    }
    virtual void *nativeDepthStencilView() {
        return nullptr;
    }
    // Metal only: the drawable already acquired this frame (nullptr if none). Never
    // acquires by itself — the renderer presents only drawables it actually rendered to.
    virtual void *nativeCurrentDrawable() {
        return nullptr;
    }
};
} // namespace Fern
