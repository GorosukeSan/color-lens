#pragma once
#include <d3d11.h>
#include <dcomp.h>
#include <dxgi1_2.h>

#include "color/filter.h"
#include "overlay/capture.h"

struct LensView {
    Filter filter;
    bool compare = false; // the left half stays original
};

// Draws the last captured frame through a filter into the overlay window. The methods throw winrt::hresult_error;
// the caller makes sure that only one of them runs at a time.
class LensRenderer {
public:
    LensRenderer(HWND overlay, SIZE size);

    const capture::Device& Device() const { return device_; }
    void SetFrame(const capture::Frame& frame);
    void Draw(const LensView& view, SIZE size); // does nothing before the first frame

private:
    void CreatePipeline();
    void CreateSwapChain(HWND overlay);

    capture::Device device_;
    SIZE size_;
    winrt::com_ptr<IDXGISwapChain1> swapChain_;
    winrt::com_ptr<IDCompositionDevice> composition_;
    winrt::com_ptr<IDCompositionTarget> compositionTarget_;
    winrt::com_ptr<IDCompositionVisual> visual_;
    winrt::com_ptr<ID3D11VertexShader> vertexShader_;
    winrt::com_ptr<ID3D11PixelShader> pixelShader_;
    winrt::com_ptr<ID3D11Buffer> constants_;
    winrt::com_ptr<ID3D11SamplerState> sampler_;
    winrt::com_ptr<ID3D11Texture2D> frame_; // a copy, because the capture reuses its own textures
    winrt::com_ptr<ID3D11ShaderResourceView> frameView_;
    SIZE frameSize_{};
};
