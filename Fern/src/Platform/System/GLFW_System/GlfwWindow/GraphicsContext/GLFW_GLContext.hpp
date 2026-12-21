#pragma once

#include "Fern/GraphicsContext/FrameBufferSize.hpp"
#include "Fern/GraphicsContext/GraphicsContext.hpp"

#define GLFW_INCLUDE_NONE // the context loads no GL function itself: the renderer does, through getProcAddress
#include <GLFW/glfw3.h>

#include <cstdint>

namespace Fern {

// GLFW based context
class GLFW_GLContext : public GraphicsContext {
public:
    GLFW_GLContext(GLFWwindow *windowHandle);
    void setCurrent() override;
    void releaseDrawingContext() override;
    void swapBuffers() override;
    void update() override;
    uint32_t getDefaultFrameBufferId() override;
    Size getDefaultFrameBufferSize() override;
    void *getProcAddress(const char *name) override;
    // The size of the framebuffer of the window in pixels, as GLFW reports it. Said by the
    // window on its own thread: GLFW answers nothing on the thread that draws.
    void setFrameBufferSize(int width, int height);

private:
    GLFWwindow *m_windowHandle;
    FrameBufferSize m_frameBufferSize;
};

} // namespace Fern
