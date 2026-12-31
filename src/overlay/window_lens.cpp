#include "overlay/window_lens.h"

#include <dwmapi.h>

#include <algorithm>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <thread>

#include "core/text.h"
#include "overlay/target_watcher.h"

namespace {

constexpr wchar_t kOverlayClass[] = L"ColorLensOpen.Overlay";

bool IsTopmost(HWND window) { return (GetWindowLongW(window, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0; }

bool IsHidden(HWND window) {
    BOOL cloaked = FALSE;
    DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked));
    return cloaked || IsIconic(window) || !IsWindowVisible(window);
}

// Without the invisible resize borders that GetWindowRect includes.
RECT VisibleBounds(HWND window) {
    RECT bounds{};
    if (FAILED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &bounds, sizeof(bounds))))
        GetWindowRect(window, &bounds);
    return bounds;
}

SIZE SizeOf(const RECT& r) { return {r.right - r.left, r.bottom - r.top}; }

winrt::Windows::Graphics::SizeInt32 MonitorSize(HWND window) {
    MONITORINFO monitor{sizeof(monitor)};
    GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor);
    return {SizeOf(monitor.rcMonitor).cx, SizeOf(monitor.rcMonitor).cy};
}

winrt::Windows::Graphics::SizeInt32 Larger(const winrt::Windows::Graphics::SizeInt32& a,
                                           const winrt::Windows::Graphics::SizeInt32& b) {
    return {std::max(a.Width, b.Width), std::max(a.Height, b.Height)};
}

HWND CreateOverlay() {
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW windowClass{sizeof(windowClass)};
    windowClass.lpfnWndProc = DefWindowProcW;
    windowClass.hInstance = instance;
    windowClass.lpszClassName = kOverlayClass;
    RegisterClassExW(&windowClass); // fails harmlessly from the second time on
    // Layered + transparent lets the mouse through to the window below.
    const HWND overlay = CreateWindowExW(
        WS_EX_NOREDIRECTIONBITMAP | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kOverlayClass,
        L"Color Lens overlay", WS_POPUP, 0, 0, 16, 16, nullptr, nullptr, instance, nullptr);
    winrt::check_pointer(overlay);
    SetLayeredWindowAttributes(overlay, 0, 255, LWA_ALPHA);
    return overlay;
}

} // namespace

class WindowLens::Lens : public std::enable_shared_from_this<Lens> {
public:
    Lens(HWND target, const LensView& view, const Events& events)
        : target_(target), events_(events), overlay_(CreateOverlay()), view_(view) {}
    ~Lens() { Close(); }

    void Open() {
        bounds_ = VisibleBounds(target_);
        size_ = {std::max(1L, SizeOf(bounds_).cx), std::max(1L, SizeOf(bounds_).cy)};
        renderer_.emplace(overlay_, size_);
        StartCapture();
        drawing_ = std::jthread([this](std::stop_token stop) { DrawUntil(stop); });
        watcher_.emplace(target_, [this] { Follow(); });
        Follow();
    }

    void Close() {
        watcher_.reset();
        {
            // From here on a frame handler that is still running does nothing.
            std::lock_guard lock(mutex_);
            closing_ = true;
        }
        if (capture_.item) capture::EndInBackground(std::exchange(capture_, {}));
        if (drawing_.joinable()) {
            drawing_.request_stop();
            drawing_.join();
        }
        renderer_.reset();
        if (overlay_) DestroyWindow(std::exchange(overlay_, nullptr));
    }

    HWND Target() const { return target_; }

    void SetView(const LensView& view) {
        std::lock_guard lock(mutex_);
        view_ = view;
        RequestDraw();
    }

private:
    void Notify(UINT message) const { PostMessageW(events_.owner, message, reinterpret_cast<WPARAM>(target_), 0); }

    void StartCapture() {
        const auto item = capture_.item = capture::ItemForWindow(target_);
        // Frames are cut off at the size of the pool, and a window that grows without repainting afterwards would never
        // send a whole one. With room for the monitor this cannot happen in ordinary use.
        poolSize_ = Larger(item.Size(), MonitorSize(target_));
        capture_.pool = capture::wgc::Direct3D11CaptureFramePool::CreateFreeThreaded(renderer_->Device().winrt,
                                                                                     capture::kPixelFormat, 2, poolSize_);
        const std::weak_ptr<Lens> weak = weak_from_this();
        capture_.frameArrived = capture_.pool.FrameArrived(winrt::auto_revoke, [weak](const auto&, const auto&) {
            if (const auto self = weak.lock()) self->OnFrame();
        });
        capture_.itemClosed = item.Closed(winrt::auto_revoke, [events = events_, target = target_](const auto&, const auto&) {
            PostMessageW(events.owner, events.targetClosed, reinterpret_cast<WPARAM>(target), 0);
        });
        capture_.session = capture::CreateSession(capture_.pool, item);
        capture_.session.StartCapture();
    }

    void OnFrame() {
        std::lock_guard lock(mutex_);
        if (closing_) return;
        try {
            const auto frame = capture_.pool.TryGetNextFrame();
            if (!frame) return;
            renderer_->SetFrame(capture::Unwrap(frame));
            const auto content = frame.ContentSize();
            frame.Close();
            if (Larger(content, poolSize_) != poolSize_) {
                poolSize_ = Larger(content, poolSize_);
                capture_.pool.Recreate(renderer_->Device().winrt, capture::kPixelFormat, 2, poolSize_);
            }
            RequestDraw();
        } catch (const winrt::hresult_error&) {
            Notify(events_.drawingFailed);
        }
    }

    // Drawing waits for the screen refresh, so it has a thread of its own. The caller holds the mutex.
    void RequestDraw() {
        drawRequested_ = true;
        wake_.notify_one();
    }

    void DrawUntil(std::stop_token stop) {
        std::unique_lock lock(mutex_);
        while (wake_.wait(lock, stop, [this] { return drawRequested_; })) {
            drawRequested_ = false;
            try {
                renderer_->Draw(view_, size_);
            } catch (const winrt::hresult_error&) {
                Notify(events_.drawingFailed);
                return;
            }
        }
    }

    void Follow() {
        if (!IsWindow(target_)) {
            Notify(events_.targetClosed);
            return;
        }
        if (IsHidden(target_)) {
            if (std::exchange(shown_, false)) ShowWindow(overlay_, SW_HIDE);
            return;
        }
        const RECT bounds = VisibleBounds(target_);
        const SIZE size = SizeOf(bounds);
        if (size.cx <= 0 || size.cy <= 0) return;
        const bool inPlace = shown_ && EqualRect(&bounds, &bounds_);
        const bool inOrder = GetWindow(target_, GW_HWNDPREV) == overlay_ && IsTopmost(target_) == IsTopmost(overlay_);
        if (inPlace && inOrder) return;
        PlaceOverlay(bounds, inOrder);
        bounds_ = bounds;
        shown_ = true;
        std::lock_guard lock(mutex_);
        if (size.cx != size_.cx || size.cy != size_.cy) {
            size_ = size;
            RequestDraw(); // the window may not repaint by itself after a change of size
        }
    }

    void PlaceOverlay(const RECT& bounds, bool inOrder) {
        const SIZE size = SizeOf(bounds);
        const UINT flags = SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_NOOWNERZORDER | (inOrder ? SWP_NOZORDER : 0);
        SetWindowPos(overlay_, inOrder ? nullptr : PlaceInStack(), bounds.left, bounds.top, size.cx, size.cy, flags);
        if (inOrder) return;
        // Entering the topmost or the normal band puts the overlay at its front; move it down to the target.
        const HWND above = GetWindow(target_, GW_HWNDPREV);
        if (above && above != overlay_)
            SetWindowPos(overlay_, above, 0, 0, 0, 0, SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE | SWP_NOOWNERZORDER);
    }

    HWND PlaceInStack() const {
        const bool topmost = IsTopmost(target_);
        if (topmost != IsTopmost(overlay_)) return topmost ? HWND_TOPMOST : HWND_NOTOPMOST;
        const HWND above = GetWindow(target_, GW_HWNDPREV);
        if (!above) return topmost ? HWND_TOPMOST : HWND_TOP;
        return IsTopmost(above) && !topmost ? HWND_TOP : above;
    }

    // Used by the owner's thread only.
    const HWND target_;
    const Events events_;
    HWND overlay_;
    RECT bounds_{};
    bool shown_ = false;
    std::optional<TargetWatcher> watcher_;

    // Shared with the capture and the drawing thread.
    std::mutex mutex_;
    std::condition_variable_any wake_;
    bool closing_ = false;
    bool drawRequested_ = false;
    LensView view_;
    SIZE size_{};
    std::optional<LensRenderer> renderer_;
    capture::Session capture_; // the pool is shared; the rest is used by the owner's thread only
    winrt::Windows::Graphics::SizeInt32 poolSize_{};

    std::jthread drawing_;
};

WindowLens::WindowLens() = default;
WindowLens::~WindowLens() { Stop(); }

bool WindowLens::Start(HWND target, const LensView& view, const Events& events, std::string& error) {
    Stop();
    std::shared_ptr<Lens> lens;
    try {
        lens = std::make_shared<Lens>(target, view, events);
        lens->Open();
    } catch (const winrt::hresult_error& e) {
        if (lens) lens->Close();
        error = ErrorText("cannot filter this window", e.code());
        return false;
    }
    lens_ = std::move(lens);
    return true;
}

void WindowLens::Stop() {
    // Closed here rather than by the last reference, which a capture thread may hold: a window can be destroyed only by
    // the thread that created it.
    if (const auto lens = std::exchange(lens_, nullptr)) lens->Close();
}

void WindowLens::SetView(const LensView& view) {
    if (lens_) lens_->SetView(view);
}

HWND WindowLens::Target() const { return lens_ ? lens_->Target() : nullptr; }
