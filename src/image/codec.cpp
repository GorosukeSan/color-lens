#include <windows.h>

#include <wincodec.h>
#include <winrt/base.h>

#include "core/text.h"
#include "image/image.h"

using winrt::check_hresult;
using winrt::com_ptr;

namespace {

constexpr uint64_t kMaximumPixels = 200'000'000;

com_ptr<IWICImagingFactory> Factory() { return winrt::create_instance<IWICImagingFactory>(CLSID_WICImagingFactory); }

WICBitmapTransformOptions ExifTransform(IWICBitmapFrameDecode* frame) {
    com_ptr<IWICMetadataQueryReader> metadata;
    if (FAILED(frame->GetMetadataQueryReader(metadata.put()))) return WICBitmapTransformRotate0;
    PROPVARIANT value;
    PropVariantInit(&value);
    // The orientation tag of a JPEG, then of a TIFF.
    if (FAILED(metadata->GetMetadataByName(L"/app1/ifd/{ushort=274}", &value)))
        metadata->GetMetadataByName(L"/ifd/{ushort=274}", &value);
    const int orientation = value.vt == VT_UI2 ? value.uiVal : 1;
    PropVariantClear(&value);
    switch (orientation) {
    case 2: return WICBitmapTransformFlipHorizontal;
    case 3: return WICBitmapTransformRotate180;
    case 4: return WICBitmapTransformFlipVertical;
    // WIC flips first and then rotates.
    case 5: return static_cast<WICBitmapTransformOptions>(WICBitmapTransformRotate270 | WICBitmapTransformFlipHorizontal);
    case 6: return WICBitmapTransformRotate90;
    case 7: return static_cast<WICBitmapTransformOptions>(WICBitmapTransformRotate90 | WICBitmapTransformFlipHorizontal);
    case 8: return WICBitmapTransformRotate270;
    default: return WICBitmapTransformRotate0;
    }
}

void FlattenOntoWhite(std::vector<uint8_t>& bgra) {
    for (size_t i = 0; i < bgra.size(); i += 4) {
        const int alpha = bgra[i + 3];
        if (alpha == 255) continue;
        for (int channel = 0; channel < 3; ++channel)
            bgra[i + channel] = static_cast<uint8_t>((bgra[i + channel] * alpha + 255 * (255 - alpha) + 127) / 255);
        bgra[i + 3] = 255;
    }
}

void EncodePng(const std::wstring& path, const Image& image) {
    const auto factory = Factory();
    com_ptr<IWICStream> stream;
    check_hresult(factory->CreateStream(stream.put()));
    check_hresult(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE));
    com_ptr<IWICBitmapEncoder> encoder;
    check_hresult(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, encoder.put()));
    check_hresult(encoder->Initialize(stream.get(), WICBitmapEncoderNoCache));
    com_ptr<IWICBitmapFrameEncode> frame;
    check_hresult(encoder->CreateNewFrame(frame.put(), nullptr));
    check_hresult(frame->Initialize(nullptr));
    check_hresult(frame->SetSize(image.width, image.height));
    WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
    check_hresult(frame->SetPixelFormat(&format));
    if (format != GUID_WICPixelFormat32bppBGRA) winrt::throw_hresult(WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT);
    check_hresult(frame->WritePixels(image.height, image.width * 4, static_cast<UINT>(image.bgra.size()),
                                     const_cast<BYTE*>(image.bgra.data())));
    check_hresult(frame->Commit());
    check_hresult(encoder->Commit());
}

} // namespace

bool LoadImageFile(const std::wstring& path, Image& image, std::string& error) {
    try {
        const auto factory = Factory();
        com_ptr<IWICBitmapDecoder> decoder;
        check_hresult(factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand,
                                                         decoder.put()));
        com_ptr<IWICBitmapFrameDecode> frame;
        check_hresult(decoder->GetFrame(0, frame.put()));
        UINT width = 0, height = 0;
        check_hresult(frame->GetSize(&width, &height));
        if (width == 0 || height == 0 || static_cast<uint64_t>(width) * height > kMaximumPixels) {
            error = "image too large or empty";
            return false;
        }
        com_ptr<IWICFormatConverter> converter;
        check_hresult(factory->CreateFormatConverter(converter.put()));
        check_hresult(converter->Initialize(frame.get(), GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0,
                                            WICBitmapPaletteTypeCustom));
        com_ptr<IWICBitmapSource> source = converter;
        if (const auto transform = ExifTransform(frame.get()); transform != WICBitmapTransformRotate0) {
            // Rotating asks for the pixels in an order that a decoder serves slowly, so they are held in memory.
            com_ptr<IWICBitmap> held;
            check_hresult(factory->CreateBitmapFromSource(converter.get(), WICBitmapCacheOnLoad, held.put()));
            com_ptr<IWICBitmapFlipRotator> rotator;
            check_hresult(factory->CreateBitmapFlipRotator(rotator.put()));
            check_hresult(rotator->Initialize(held.get(), transform));
            source = rotator;
        }
        check_hresult(source->GetSize(&width, &height));
        image = Image::Blank(static_cast<int>(width), static_cast<int>(height));
        check_hresult(source->CopyPixels(nullptr, width * 4, static_cast<UINT>(image.bgra.size()), image.bgra.data()));
        FlattenOntoWhite(image.bgra);
        return true;
    } catch (const winrt::hresult_error& e) {
        error = ErrorText("cannot open image", e.code());
        return false;
    }
}

bool SavePng(const std::wstring& path, const Image& image, std::string& error) {
    const std::wstring temporary = path + L".tmp";
    try {
        EncodePng(temporary, image);
        winrt::check_bool(MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING));
        return true;
    } catch (const winrt::hresult_error& e) {
        DeleteFileW(temporary.c_str());
        error = ErrorText("cannot write file", e.code());
        return false;
    }
}
