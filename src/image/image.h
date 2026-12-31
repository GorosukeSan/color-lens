#pragma once
#include <cstdint>
#include <string>
#include <vector>

struct Image {
    int width = 0;
    int height = 0;
    std::vector<uint8_t> bgra; // top-down, no padding

    static Image Blank(int width, int height) {
        return {width, height, std::vector<uint8_t>(static_cast<size_t>(width) * height * 4, 255)};
    }
    uint8_t* Row(int y) { return bgra.data() + static_cast<size_t>(y) * width * 4; }
    const uint8_t* Row(int y) const { return bgra.data() + static_cast<size_t>(y) * width * 4; }
};

// Anything Windows can decode. Transparency is flattened onto white, and a photo is turned the way its EXIF data says.
bool LoadImageFile(const std::wstring& path, Image& image, std::string& error);

// Leaves an existing file untouched when it fails.
bool SavePng(const std::wstring& path, const Image& image, std::string& error);

Image Resize(const Image& source, int width, int height);
