#pragma once
#include <windows.h>

#include <memory>
#include <string>

#include "overlay/lens_renderer.h"

// Shows a filtered live picture of one window in a click-through overlay right above that window, and follows it when
// it moves, changes its size or its place in the stack. Use from one thread, the one with the message loop.
class WindowLens {
public:
    // Messages posted to the owner when the lens can no longer run; the owner then calls Stop. wParam is the target,
    // so that a late message about an earlier target can be told apart.
    struct Events {
        HWND owner;
        UINT targetClosed;
        UINT drawingFailed;
    };

    WindowLens();
    ~WindowLens();

    bool Start(HWND target, const LensView& view, const Events& events, std::string& error);
    void Stop();
    void SetView(const LensView& view);
    bool Running() const { return lens_ != nullptr; }
    HWND Target() const;

private:
    class Lens;
    std::shared_ptr<Lens> lens_;
};
