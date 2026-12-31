#include "image/sheet.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <format>
#include <memory>

#include "color/filter.h"
#include "core/files.h"

namespace {

constexpr uint64_t kMaximumPixels = 300'000'000;
constexpr int kPairedColumns = 5; // original + four simulations, with each correction under its simulation

struct Tile {
    Vision vision;
    Mode mode;
    int slot;
};

std::vector<Tile> ChooseTiles(const SheetOptions& options) {
    std::vector<Tile> tiles{{Vision::Normal, Mode::Simulate, 0}};
    int slot = 1;
    if (options.simulate)
        for (const Vision vision : kDeficiencies) tiles.push_back({vision, Mode::Simulate, slot++});
    if (options.correct)
        for (const Vision vision : kCorrectable) tiles.push_back({vision, Mode::Correct, slot++});
    return tiles;
}

int ChooseColumns(const SheetOptions& options, int tiles) {
    if (options.columns > 0) return std::min(options.columns, tiles);
    if (options.simulate && options.correct) return kPairedColumns;
    return tiles <= 3 ? tiles : 3;
}

std::wstring Label(const Tile& tile, int severity) {
    if (tile.vision == Vision::Normal) return L"Original";
    if (!HasSeverity(tile.vision)) return std::wstring(VisionName(tile.vision)) + L" (luminance only)";
    return std::format(L"{} {}% {}", VisionName(tile.vision), severity, tile.mode == Mode::Correct ? L"corrected" : L"simulated");
}

struct GdiDeleter {
    void operator()(HGDIOBJ object) const { DeleteObject(object); }
};
using GdiObject = std::unique_ptr<void, GdiDeleter>;

struct DcDeleter {
    void operator()(HDC dc) const { DeleteDC(dc); }
};
using MemoryDc = std::unique_ptr<std::remove_pointer_t<HDC>, DcDeleter>;

void DrawLabel(Image& target, int x, int y, int width, int height, const std::wstring& text) {
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(info.bmiHeader), width, -height, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void* pixels = nullptr;
    const GdiObject bitmap(CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &pixels, nullptr, 0));
    const int fontHeight = height * 6 / 10;
    const GdiObject font(CreateFontW(-fontHeight, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0,
                                     L"Segoe UI"));
    const GdiObject background(CreateSolidBrush(RGB(32, 32, 32)));
    if (!bitmap || !font || !background) return;
    {
        const MemoryDc dc(CreateCompatibleDC(nullptr));
        const HGDIOBJ oldBitmap = SelectObject(dc.get(), bitmap.get());
        const HGDIOBJ oldFont = SelectObject(dc.get(), font.get());
        const RECT all{0, 0, width, height};
        FillRect(dc.get(), &all, static_cast<HBRUSH>(background.get()));
        SetBkMode(dc.get(), TRANSPARENT);
        SetTextColor(dc.get(), RGB(240, 240, 240));
        RECT inside{fontHeight / 2, 0, width - fontHeight / 2, height};
        DrawTextW(dc.get(), text.c_str(), static_cast<int>(text.size()), &inside,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        GdiFlush();
        SelectObject(dc.get(), oldFont);
        SelectObject(dc.get(), oldBitmap);
    }
    for (int row = 0; row < height; ++row) {
        const uint8_t* from = static_cast<const uint8_t*>(pixels) + static_cast<size_t>(row) * width * 4;
        uint8_t* to = target.Row(y + row) + static_cast<size_t>(x) * 4;
        std::memcpy(to, from, static_cast<size_t>(width) * 4);
        for (int column = 0; column < width; ++column) to[column * 4 + 3] = 255; // GDI clears alpha
    }
}

void Copy(const Image& tile, Image& target, int x, int y) {
    for (int row = 0; row < tile.height; ++row)
        std::memcpy(target.Row(y + row) + static_cast<size_t>(x) * 4, tile.Row(row), static_cast<size_t>(tile.width) * 4);
}

} // namespace

bool MakeSheet(const Image& source, const SheetOptions& options, Sheet& sheet, std::string& error) {
    if (source.width <= 0 || source.height <= 0) {
        error = "empty image";
        return false;
    }
    std::vector<Tile> tiles = ChooseTiles(options);
    if (tiles.size() == 1) {
        error = "nothing to show (simulate and correct are both off)";
        return false;
    }
    const int count = static_cast<int>(tiles.size());
    const int columns = ChooseColumns(options, count);
    if (options.simulate && options.correct && columns == kPairedColumns)
        for (Tile& tile : tiles)
            if (tile.mode == Mode::Correct) ++tile.slot; // skips the place under the original

    const int tileWidth = std::clamp(options.tileWidth > 0 ? options.tileWidth : std::min(source.width, 640), kMinimumTileWidth,
                                     kMaximumTileWidth);
    const int tileHeight =
        std::max(1, static_cast<int>(std::lround(static_cast<double>(source.height) * tileWidth / source.width)));
    const int rows = tiles.back().slot / columns + 1;
    const int gap = std::max(4, tileWidth / 80);
    const int labelHeight = options.labels ? std::clamp(tileWidth / 16, 20, 40) : 0;
    const int width = columns * tileWidth + (columns + 1) * gap;
    const int64_t height = static_cast<int64_t>(rows) * (labelHeight + tileHeight) + (rows + 1) * gap;
    if (static_cast<uint64_t>(width) * height > kMaximumPixels) {
        error = "sheet would be too large; lower the tile width";
        return false;
    }

    Image canvas = Image::Blank(width, static_cast<int>(height));
    for (size_t i = 0; i < canvas.bgra.size(); i += 4) std::memset(&canvas.bgra[i], 64, 3);
    const Image original = Resize(source, tileWidth, tileHeight);
    for (const Tile& tile : tiles) {
        const int x = gap + tile.slot % columns * (tileWidth + gap);
        const int y = gap + tile.slot / columns * (labelHeight + tileHeight + gap);
        Image picture = original;
        if (tile.vision != Vision::Normal) ApplyFilter(picture.bgra, MakeFilter({tile.vision, tile.mode, options.severity}));
        if (labelHeight > 0) DrawLabel(canvas, x, y, tileWidth, labelHeight, Label(tile, options.severity));
        Copy(picture, canvas, x, y + labelHeight);
    }
    sheet = {std::move(canvas), count, columns, tileWidth, tileHeight};
    return true;
}

std::wstring SheetPath(const std::wstring& imagePath) { return WithoutExtension(imagePath) + L".cvd.png"; }
