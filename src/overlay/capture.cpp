#include "overlay/capture.h"

#include <d3d11_4.h>
#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>
#include <winrt/Windows.Foundation.Metadata.h>
#include <winrt/Windows.Security.Authorization.AppCapabilityAccess.h>

#include <algorithm>
#include <condition_variable>
#include <cstring>
#include <memory>
#include <mutex>
#include <thread>

#include "core/text.h"

using winrt::check_hresult;
using winrt::com_ptr;

namespace capture {
namespace {

bool HasSessionProperty(const wchar_t* name) {
    return winrt::Windows::Foundation::Metadata::ApiInformation::IsPropertyPresent(
        winrt::name_of<wgc::GraphicsCaptureSession>(), name);
}

void RequestBorderlessAccess() {
    // Waiting for the answer is not allowed on a thread with a message loop, hence the thread.
    std::thread([] {
        try {
            winrt::init_apartment(winrt::apartment_type::multi_threaded);
            wgc::GraphicsCaptureAccess::RequestAccessAsync(wgc::GraphicsCaptureAccessKind::Borderless).get();
        } catch (const winrt::hresult_error&) {
            // Refused: the border stays, the capture works all the same.
        }
    }).join();
}

} // namespace

Device CreateDevice() {
    Device device;
    const auto create = [&](D3D_DRIVER_TYPE type) {
        return D3D11CreateDevice(nullptr, type, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION,
                                 device.d3d.put(), nullptr, device.context.put());
    };
    if (FAILED(create(D3D_DRIVER_TYPE_HARDWARE))) check_hresult(create(D3D_DRIVER_TYPE_WARP));
    // Frames arrive on a thread of the capture service while another thread draws.
    device.d3d.as<ID3D11Multithread>()->SetMultithreadProtected(TRUE);
    com_ptr<::IInspectable> inspectable;
    check_hresult(CreateDirect3D11DeviceFromDXGIDevice(device.d3d.as<IDXGIDevice>().get(), inspectable.put()));
    device.winrt = inspectable.as<wgd::IDirect3DDevice>();
    return device;
}

wgc::GraphicsCaptureItem ItemForWindow(HWND window) {
    if (!wgc::GraphicsCaptureSession::IsSupported()) winrt::throw_hresult(HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED));
    const auto interop = winrt::get_activation_factory<wgc::GraphicsCaptureItem, IGraphicsCaptureItemInterop>();
    wgc::GraphicsCaptureItem item{nullptr};
    check_hresult(interop->CreateForWindow(window, winrt::guid_of<wgc::GraphicsCaptureItem>(), winrt::put_abi(item)));
    return item;
}

wgc::GraphicsCaptureSession CreateSession(const wgc::Direct3D11CaptureFramePool& pool, const wgc::GraphicsCaptureItem& item) {
    const auto session = pool.CreateCaptureSession(item);
    if (HasSessionProperty(L"IsCursorCaptureEnabled")) session.IsCursorCaptureEnabled(false);
    if (HasSessionProperty(L"IsBorderRequired")) {
        static std::once_flag requested;
        std::call_once(requested, RequestBorderlessAccess);
        session.IsBorderRequired(false);
    }
    return session;
}

void EndInBackground(Session&& session) {
    std::thread([ended = std::move(session)]() mutable {
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
        try {
            ended.frameArrived.revoke(); // before the pool closes: a closed pool cannot be unsubscribed from
            ended.itemClosed.revoke();
            if (ended.session) ended.session.Close();
            if (ended.pool) ended.pool.Close();
        } catch (const winrt::hresult_error&) {
            // Refused, for example at the end of the Windows session. Releasing the objects has to do then.
        }
    }).detach();
}

Frame Unwrap(const wgc::Direct3D11CaptureFrame& frame) {
    Frame result;
    const auto access = frame.Surface().as<::Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess>();
    check_hresult(access->GetInterface(IID_PPV_ARGS(result.texture.put())));
    D3D11_TEXTURE2D_DESC description;
    result.texture->GetDesc(&description);
    const auto content = frame.ContentSize();
    result.width = std::min(content.Width, static_cast<int>(description.Width));
    result.height = std::min(content.Height, static_cast<int>(description.Height));
    return result;
}

} // namespace capture

namespace {

Image ReadBack(const capture::Device& device, const capture::Frame& frame) {
    D3D11_TEXTURE2D_DESC description;
    frame.texture->GetDesc(&description);
    description.Usage = D3D11_USAGE_STAGING;
    description.BindFlags = 0;
    description.MiscFlags = 0;
    description.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    com_ptr<ID3D11Texture2D> staging;
    check_hresult(device.d3d->CreateTexture2D(&description, nullptr, staging.put()));
    device.context->CopyResource(staging.get(), frame.texture.get());
    D3D11_MAPPED_SUBRESOURCE mapped;
    check_hresult(device.context->Map(staging.get(), 0, D3D11_MAP_READ, 0, &mapped));
    Image image = Image::Blank(frame.width, frame.height);
    for (int y = 0; y < image.height; ++y)
        std::memcpy(image.Row(y), static_cast<const uint8_t*>(mapped.pData) + static_cast<size_t>(y) * mapped.RowPitch,
                    static_cast<size_t>(image.width) * 4);
    device.context->Unmap(staging.get(), 0);
    for (size_t i = 3; i < image.bgra.size(); i += 4) image.bgra[i] = 255;
    return image;
}

// Shared with the frame handler, which can still be running after the wait below has given up.
struct Snapshot {
    std::mutex mutex;
    std::condition_variable arrived;
    bool done = false;
    HRESULT result = S_OK;
    Image image;
};

} // namespace

bool CaptureWindow(HWND window, Image& image, std::string& error) {
    if (!IsWindow(window)) {
        error = "window not found";
        return false;
    }
    if (IsIconic(window)) {
        error = "window is minimized";
        return false;
    }
    capture::Session running;
    bool captured = false;
    try {
        const capture::Device device = capture::CreateDevice();
        running.item = capture::ItemForWindow(window);
        running.pool = capture::wgc::Direct3D11CaptureFramePool::CreateFreeThreaded(device.winrt, capture::kPixelFormat, 1,
                                                                                running.item.Size());
        running.session = capture::CreateSession(running.pool, running.item);
        const auto snapshot = std::make_shared<Snapshot>();
        running.frameArrived = running.pool.FrameArrived(winrt::auto_revoke, [snapshot, device](const auto& sender, const auto&) {
            std::lock_guard lock(snapshot->mutex);
            if (snapshot->done) return;
            try {
                const auto frame = sender.TryGetNextFrame();
                if (!frame) return;
                snapshot->image = ReadBack(device, capture::Unwrap(frame));
            } catch (const winrt::hresult_error& e) {
                snapshot->result = e.code();
            }
            snapshot->done = true;
            snapshot->arrived.notify_one();
        });
        running.session.StartCapture();
        std::unique_lock lock(snapshot->mutex);
        const bool arrived = snapshot->arrived.wait_for(lock, std::chrono::seconds(3), [&] { return snapshot->done; });
        snapshot->done = true;
        if (arrived) {
            check_hresult(snapshot->result);
            image = std::move(snapshot->image);
            captured = true;
        } else {
            error = "no frame within 3 s";
        }
    } catch (const winrt::hresult_error& e) {
        error = ErrorText("cannot capture the window", e.code());
    }
    capture::EndInBackground(std::move(running));
    return captured;
}
