#pragma once
#include <cstdint>

#include "color/vision.h"

using Rgb = uint32_t; // 0xRRGGBB

struct ColorPair {
    Rgb a = 0;
    Rgb b = 0;
    bool operator==(const ColorPair&) const = default;
};

struct PairComparison {
    ColorPair seen;
    double difference; // distance in OKLab x 100
    const wchar_t* rating;
};

// How two colors look with the given vision, and how far apart they are then.
PairComparison ComparePair(const ColorPair& pair, Vision vision, int severity);
