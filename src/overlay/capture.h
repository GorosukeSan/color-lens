#pragma once
#include <windows.h>

#include <d3d11.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>

#include <string>

#include "image/image.h"

// What the window lens and the single snapshot have in common: Windows.Graphics.Capture on a Direct3D 11 device.
// The functions that return a value throw winrt::hresult_error.

namespace capture {

namespace wgc = winrt::Windows::Graphics::Capture;
namespace wgd = winrt::Windows::Graphics::DirectX::Direct3D11;

inline constexpr auto kPixelFormat = winrt::Windows::Graphics::DirectX::DirectXPixelFormat::B8G8R8A8UIntNormalized;

struct Device {
    winrt::com_ptr<ID3D11Device> d3d;
    winrt::com_ptr<ID3D11DeviceContext> context;
    wgd::IDirect3DDevice winrt{nullptr};
};

Device CreateDevice(); // falls back to software rendering when there is no usable GPU

wgc::GraphicsCaptureItem ItemForWindow(HWND window);

// Everything that belongs to one running capture.
struct Session {
    wgc::GraphicsCaptureItem item{nullptr};
    wgc::Direct3D11CaptureFramePool pool{nullptr};
    wgc::GraphicsCaptureSession session{nullptr};
    wgc::Direct3D11CaptureFramePool::FrameArrived_revoker frameArrived;
    wgc::GraphicsCaptureItem::Closed_revoker itemClosed;
};

// Closing waits for the capture service of Windows, which sometimes never answers. So it happens on a thread that nobody
// waits for. Handlers can still run for a moment after this returns.
void EndInBackground(Session&& session);

// A session without the mouse pointer and, where Windows allows it, without the yellow border.
wgc::GraphicsCaptureSession CreateSession(const wgc::Direct3D11CaptureFramePool& pool, const wgc::GraphicsCaptureItem& item);

struct Frame {
    winrt::com_ptr<ID3D11Texture2D> texture; // can be larger than the content
    int width = 0;
    int height = 0;
};
Frame Unwrap(const wgc::Direct3D11CaptureFrame& frame);

} // namespace capture

// One frame of one window: only its own pixels, whatever lies on top of it.
bool CaptureWindow(HWND window, Image& image, std::string& error);
