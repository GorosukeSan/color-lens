#include "overlay/target_watcher.h"

#include <utility>

namespace {

TargetWatcher* g_active = nullptr;

// Cloaking and some changes of the stacking order raise no event, so the state is also looked at regularly.
constexpr UINT kPollMilliseconds = 100;

} // namespace

TargetWatcher::TargetWatcher(HWND target, std::function<void()> onChange) : onChange_(std::move(onChange)) {
    g_active = this;
    DWORD processId = 0;
    GetWindowThreadProcessId(target, &processId);
    const auto hook = [](DWORD first, DWORD last, DWORD process) {
        return SetWinEventHook(first, last, nullptr, OnEvent, process, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    };
    hooks_ = {hook(EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE, processId),
              hook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_MINIMIZEEND, 0),
              hook(EVENT_OBJECT_REORDER, EVENT_OBJECT_REORDER, 0)};
    timer_ = SetTimer(nullptr, 0, kPollMilliseconds, OnTimer);
}

TargetWatcher::~TargetWatcher() {
    KillTimer(nullptr, timer_);
    for (const HWINEVENTHOOK hook : hooks_)
        if (hook) UnhookWinEvent(hook);
    g_active = nullptr;
}

void CALLBACK TargetWatcher::OnEvent(HWINEVENTHOOK, DWORD, HWND window, LONG object, LONG, DWORD, DWORD) {
    // Carets and the parts inside a window report their moves too.
    if (g_active && (object == OBJID_WINDOW || !window)) g_active->onChange_();
}

void CALLBACK TargetWatcher::OnTimer(HWND, UINT, UINT_PTR, DWORD) {
    if (g_active) g_active->onChange_();
}
