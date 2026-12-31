#include "overlay/lens_renderer.h"

#include <d3dcompiler.h>

#include "overlay/lens_shader.h"

using winrt::check_hresult;
using winrt::com_ptr;

namespace {

constexpr DXGI_FORMAT kFormat = DXGI_FORMAT_B8G8R8A8_UNORM;
constexpr UINT kBuffers = 2;

struct ShaderConstants { // the layout of the cbuffer in lens_shader.h
    float plane1[3][4];
    float plane2[3][4];
    float redistribution[3][4];
    float normal[3];
    float correct;
    float split;
    float pixel;
    float padding[2];
};

void CopyRows(const Mat3& matrix, float (&rows)[3][4]) {
    for (int row = 0; row < 3; ++row)
        for (int column = 0; column < 3; ++column) rows[row][column] = matrix.m[row][column];
}

ShaderConstants MakeConstants(const LensView& view, SIZE size) {
    ShaderConstants constants{};
    CopyRows(view.filter.plane1, constants.plane1);
    CopyRows(view.filter.plane2, constants.plane2);
    CopyRows(view.filter.redistribution, constants.redistribution);
    for (int i = 0; i < 3; ++i) constants.normal[i] = view.filter.normal[i];
    constants.correct = view.filter.correct ? 1.0f : 0.0f;
    constants.split = view.compare ? 0.5f : 0.0f;
    constants.pixel = 1.0f / static_cast<float>(size.cx);
    return constants;
}

com_ptr<ID3DBlob> Compile(const char* entry, const char* target) {
    com_ptr<ID3DBlob> code;
    check_hresult(D3DCompile(kLensShader, sizeof(kLensShader) - 1, nullptr, nullptr, nullptr, entry, target,
                             D3DCOMPILE_ENABLE_STRICTNESS, 0, code.put(), nullptr));
    return code;
}

} // namespace

LensRenderer::LensRenderer(HWND overlay, SIZE size) : device_(capture::CreateDevice()), size_(size) {
    CreatePipeline();
    CreateSwapChain(overlay);
}

void LensRenderer::CreatePipeline() {
    ID3D11Device* d3d = device_.d3d.get();
    const auto vertex = Compile("VertexMain", "vs_5_0");
    const auto pixel = Compile("PixelMain", "ps_5_0");
    check_hresult(d3d->CreateVertexShader(vertex->GetBufferPointer(), vertex->GetBufferSize(), nullptr, vertexShader_.put()));
    check_hresult(d3d->CreatePixelShader(pixel->GetBufferPointer(), pixel->GetBufferSize(), nullptr, pixelShader_.put()));
    const D3D11_BUFFER_DESC buffer{sizeof(ShaderConstants), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0};
    check_hresult(d3d->CreateBuffer(&buffer, nullptr, constants_.put()));
    D3D11_SAMPLER_DESC sampler{};
    sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler.MaxLOD = D3D11_FLOAT32_MAX;
    check_hresult(d3d->CreateSamplerState(&sampler, sampler_.put()));
}

void LensRenderer::CreateSwapChain(HWND overlay) {
    com_ptr<IDXGIFactory2> factory;
    check_hresult(CreateDXGIFactory1(IID_PPV_ARGS(factory.put())));
    DXGI_SWAP_CHAIN_DESC1 description{};
    description.Width = size_.cx;
    description.Height = size_.cy;
    description.Format = kFormat;
    description.SampleDesc.Count = 1;
    description.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    description.BufferCount = kBuffers;
    description.Scaling = DXGI_SCALING_STRETCH;
    description.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    description.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
    check_hresult(factory->CreateSwapChainForComposition(device_.d3d.get(), &description, nullptr, swapChain_.put()));
    check_hresult(DCompositionCreateDevice(device_.d3d.as<IDXGIDevice>().get(), IID_PPV_ARGS(composition_.put())));
    check_hresult(composition_->CreateTargetForHwnd(overlay, TRUE, compositionTarget_.put()));
    check_hresult(composition_->CreateVisual(visual_.put()));
    check_hresult(visual_->SetContent(swapChain_.get()));
    check_hresult(compositionTarget_->SetRoot(visual_.get()));
    check_hresult(composition_->Commit());
}

void LensRenderer::SetFrame(const capture::Frame& frame) {
    if (frame.width <= 0 || frame.height <= 0) return;
    if (!frame_ || frameSize_.cx != frame.width || frameSize_.cy != frame.height) {
        frameView_ = nullptr;
        frame_ = nullptr;
        const CD3D11_TEXTURE2D_DESC description(kFormat, frame.width, frame.height, 1, 1, D3D11_BIND_SHADER_RESOURCE);
        check_hresult(device_.d3d->CreateTexture2D(&description, nullptr, frame_.put()));
        check_hresult(device_.d3d->CreateShaderResourceView(frame_.get(), nullptr, frameView_.put()));
        frameSize_ = {frame.width, frame.height};
    }
    const D3D11_BOX content{0, 0, 0, static_cast<UINT>(frame.width), static_cast<UINT>(frame.height), 1};
    device_.context->CopySubresourceRegion(frame_.get(), 0, 0, 0, 0, frame.texture.get(), 0, &content);
}

void LensRenderer::Draw(const LensView& view, SIZE size) {
    if (!frame_ || size.cx <= 0 || size.cy <= 0) return;
    ID3D11DeviceContext* context = device_.context.get();
    if (size.cx != size_.cx || size.cy != size_.cy) {
        context->ClearState(); // nothing may refer to the buffers while they are resized
        context->Flush();
        check_hresult(swapChain_->ResizeBuffers(kBuffers, size.cx, size.cy, kFormat, 0));
        size_ = size;
    }
    com_ptr<ID3D11Texture2D> backBuffer;
    check_hresult(swapChain_->GetBuffer(0, IID_PPV_ARGS(backBuffer.put())));
    com_ptr<ID3D11RenderTargetView> target;
    check_hresult(device_.d3d->CreateRenderTargetView(backBuffer.get(), nullptr, target.put()));

    const ShaderConstants constants = MakeConstants(view, size_);
    context->UpdateSubresource(constants_.get(), 0, nullptr, &constants, 0, 0);
    const D3D11_VIEWPORT viewport{0, 0, static_cast<float>(size_.cx), static_cast<float>(size_.cy), 0, 1};
    ID3D11RenderTargetView* const targets[] = {target.get()};
    ID3D11Buffer* const buffers[] = {constants_.get()};
    ID3D11ShaderResourceView* const textures[] = {frameView_.get()};
    ID3D11SamplerState* const samplers[] = {sampler_.get()};
    context->OMSetRenderTargets(1, targets, nullptr);
    context->RSSetViewports(1, &viewport);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(vertexShader_.get(), nullptr, 0);
    context->PSSetShader(pixelShader_.get(), nullptr, 0);
    context->PSSetConstantBuffers(0, 1, buffers);
    context->PSSetShaderResources(0, 1, textures);
    context->PSSetSamplers(0, 1, samplers);
    context->Draw(3, 0);
    // The next frame is copied into this texture, which must not be bound for reading then.
    ID3D11ShaderResourceView* const none[] = {nullptr};
    context->PSSetShaderResources(0, 1, none);
    check_hresult(swapChain_->Present(1, 0));
}
