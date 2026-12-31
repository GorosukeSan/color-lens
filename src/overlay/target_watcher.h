#pragma once
#include <windows.h>

#include <array>
#include <functional>

// Calls back, on the thread that created it, whenever a window may have moved, changed its size, visibility or its
// place in the stack. One at a time: the callbacks of Windows carry no context.
class TargetWatcher {
public:
    TargetWatcher(HWND target, std::function<void()> onChange);
    ~TargetWatcher();
    TargetWatcher(const TargetWatcher&) = delete;
    TargetWatcher& operator=(const TargetWatcher&) = delete;

private:
    static void CALLBACK OnEvent(HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD);
    static void CALLBACK OnTimer(HWND, UINT, UINT_PTR, DWORD);

    std::function<void()> onChange_;
    std::array<HWINEVENTHOOK, 3> hooks_{};
    UINT_PTR timer_ = 0;
};
