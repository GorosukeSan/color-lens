#include "color/color_pair.h"

#include <array>
#include <cmath>

#include "color/filter.h"
#include "color/srgb.h"

namespace {

// OKLab, Bjorn Ottosson 2020.
std::array<double, 3> OkLab(Rgb color) {
    const auto decode = [](Rgb value) { return DecodeSrgb((value & 255) / 255.0); };
    const double r = decode(color >> 16), g = decode(color >> 8), b = decode(color);
    const double l = std::cbrt(0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b);
    const double m = std::cbrt(0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b);
    const double s = std::cbrt(0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b);
    return {0.2104542553 * l + 0.7936177850 * m - 0.0040720468 * s,
            1.9779984951 * l - 2.4285922050 * m + 0.4505937099 * s,
            0.0259040371 * l + 0.7827717662 * m - 0.8086757660 * s};
}

// Limits chosen for this tool, not taken from a standard.
const wchar_t* Rating(double difference) {
    if (difference >= 20) return L"Distinct";
    if (difference >= 10) return L"Similar";
    return L"Hard to tell apart";
}

Rgb Seen(Rgb color, const Filter& filter) {
    std::array<uint8_t, 4> pixel{static_cast<uint8_t>(color), static_cast<uint8_t>(color >> 8),
                                 static_cast<uint8_t>(color >> 16), 255};
    ApplyFilter(pixel, filter);
    return static_cast<Rgb>(pixel[2] << 16 | pixel[1] << 8 | pixel[0]);
}

} // namespace

PairComparison ComparePair(const ColorPair& pair, Vision vision, int severity) {
    ColorPair seen = pair;
    if (vision != Vision::Normal) {
        const Filter filter = MakeFilter({vision, Mode::Simulate, severity});
        seen = {Seen(pair.a, filter), Seen(pair.b, filter)};
    }
    const auto a = OkLab(seen.a), b = OkLab(seen.b);
    const double difference = 100 * std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]);
    return {seen, difference, Rating(difference)};
}
