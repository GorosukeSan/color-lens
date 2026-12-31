#pragma once
#include <string>

#include "image/image.h"

// A comparison sheet: one picture with the original and what each type of color vision makes of it.

inline constexpr int kMinimumTileWidth = 32;
inline constexpr int kMaximumTileWidth = 4096;

struct SheetOptions {
    int severity = 100;
    bool simulate = true;
    bool correct = false;
    int columns = 0;   // 0 = chosen from the number of tiles
    int tileWidth = 0; // 0 = the width of the picture, 640 at most
    bool labels = true;
};

struct Sheet {
    Image image;
    int tiles = 0;
    int columns = 0;
    int tileWidth = 0;
    int tileHeight = 0;
};

bool MakeSheet(const Image& source, const SheetOptions& options, Sheet& sheet, std::string& error);

// "photo.jpg" -> "photo.cvd.png"
std::wstring SheetPath(const std::wstring& imagePath);
