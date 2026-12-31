#pragma once
#include <cmath>

// The sRGB transfer function, from 0..1 encoded to 0..1 linear light.
inline double DecodeSrgb(double encoded) {
    return encoded <= 0.04045 ? encoded / 12.92 : std::pow((encoded + 0.055) / 1.055, 2.4);
}
