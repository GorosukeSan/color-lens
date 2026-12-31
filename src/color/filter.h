#pragma once
#include <cstdint>
#include <span>

#include "color/matrix.h"
#include "color/vision.h"

// The one definition of what a filter does to a color. The CPU path (ApplyFilter) and the pixel shader of the window
// lens both run this:
//
//     rgb = decode sRGB
//     sim = (dot(rgb, normal) >= 0 ? plane1 : plane2) * rgb
//     out = correct ? rgb + redistribution * (rgb - sim) : sim
//     encode sRGB
struct Filter {
    Mat3 plane1 = kIdentity;
    Mat3 plane2 = kIdentity;
    Vec3 normal{};
    Mat3 redistribution = kZero;
    bool correct = false;
};

Filter MakeFilter(const FilterChoice& choice);

// The same filter as a single matrix, for the full-screen effect, which can do no more than that. Tritan has two
// half-planes in Filter, so here it uses Machado's tritan matrices instead.
Mat3 MakeSingleMatrix(const FilterChoice& choice);

// 8-bit BGRA; alpha is left alone.
void ApplyFilter(std::span<uint8_t> bgra, const Filter& filter);
