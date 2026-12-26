#pragma once

#include "Fern/Base/Base.hpp"
#include "Fern/Window/Cursor.hpp"
#include "Fern/GraphicsContext/GraphicsContext.hpp"
#include "Fern/Window/Menu.hpp"

namespace Fern {

class Window {
public:
    virtual ~Window() = default;
    virtual void setTitle(const char *title) = 0;
    virtual WindowState getState() = 0;
    virtual void setState(WindowState state) = 0;
    virtual void setModifiedState(bool isUnsavedChanges) = 0;
    virtual bool getModifiedState() = 0;
    virtual void setFlags(WindowFlags flags) = 0;
    virtual void setSize(Size size) = 0;
    virtual Size getSize() = 0;
    virtual Size getDpi() = 0;
    virtual EdgeInsets getSafeAreaInsets() = 0;
    virtual Vec2 getCursorPosition() = 0;
    // The window has the keyboard now (macOS: the key window): what WindowFocus and
    // WindowLostFocus tell as it changes, asked as a state. A window of a phone has it while its
    // application is active: nothing of the system lies over it, and it is not in the background.
    virtual bool isFocused() = 0;
    virtual bool setProgressBar(float progress) = 0;
    virtual bool endProgressBar() = 0;
    virtual void setMenuBar(const MenuBar &menuBar) = 0;
    // Graphics context
    virtual GraphicsContext *getDrawingContext() = 0;
};

} // namespace Fern
