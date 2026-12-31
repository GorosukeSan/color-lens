#include "color/filter.h"

#include <algorithm>
#include <cmath>

#include "color/machado_tables.h"
#include "color/srgb.h"

namespace {

// Brettel, Vienot & Mollon 1997 for tritan: two half-planes, with white as the neutral color. Parameters from
// libDaltonLens (public domain), computed for sRGB and the Smith & Pokorny 1975 cone fundamentals.
constexpr Mat3 kBrettelTritan1{{{1.01277f, 0.13548f, -0.14826f}, {-0.01243f, 0.86812f, 0.14431f}, {0.07589f, 0.80500f, 0.11911f}}};
constexpr Mat3 kBrettelTritan2{{{0.93678f, 0.18979f, -0.12657f}, {0.06154f, 0.81526f, 0.12320f}, {-0.37562f, 1.12767f, 0.24796f}}};
constexpr Vec3 kBrettelTritanNormal{0.03901f, -0.02788f, -0.01113f};

// Relative luminance of linear sRGB.
constexpr Mat3 kLuminance{{{0.2126f, 0.7152f, 0.0722f}, {0.2126f, 0.7152f, 0.0722f}, {0.2126f, 0.7152f, 0.0722f}}};

// Daltonization after Fidaner, Lin & Ozguven: the red-green difference that is lost goes to green and blue. For
// tritan the blue-yellow difference goes to red and green in the same way.
constexpr Mat3 kRedGreenRedistribution{{{0, 0, 0}, {0.7f, 1, 0}, {0.7f, 0, 1}}};
constexpr Mat3 kBlueYellowRedistribution{{{1, 0, 0.7f}, {0, 1, 0.7f}, {0, 0, 0}}};

Mat3 Machado(const Mat3 (&table)[kMachadoSteps], float severity) {
    const float position = severity * (kMachadoSteps - 1);
    const int step = std::min(static_cast<int>(position), kMachadoSteps - 2);
    return Lerp(table[step], table[step + 1], position - step);
}

float Fraction(int severity) { return std::clamp(severity, 0, 100) / 100.0f; }

const Mat3& Redistribution(Vision vision) {
    return vision == Vision::Tritan ? kBlueYellowRedistribution : kRedGreenRedistribution;
}

uint8_t EncodeExact(double linear) {
    const double encoded = linear <= 0.0031308 ? linear * 12.92 : 1.055 * std::pow(linear, 1.0 / 2.4) - 0.055;
    return static_cast<uint8_t>(std::clamp(encoded * 255.0 + 0.5, 0.0, 255.0));
}

class TransferTables {
public:
    static const TransferTables& Get() {
        static const TransferTables tables;
        return tables;
    }

    float Decoded(uint8_t value) const { return decoded_[value]; }

    uint8_t Encoded(float linear) const {
        if (linear <= 0) return 0;
        if (linear >= 1) return 255;
        // The curve is too steep near zero for the steps of the table.
        if (linear < 0.01f) return EncodeExact(linear);
        return encoded_[static_cast<int>(linear * kEncodeSteps + 0.5f)];
    }

private:
    static constexpr int kEncodeSteps = 4096;

    TransferTables() {
        for (int i = 0; i < 256; ++i) decoded_[i] = static_cast<float>(DecodeSrgb(i / 255.0));
        for (int i = 0; i <= kEncodeSteps; ++i) encoded_[i] = EncodeExact(i / static_cast<double>(kEncodeSteps));
    }

    float decoded_[256];
    uint8_t encoded_[kEncodeSteps + 1];
};

} // namespace

Filter MakeFilter(const FilterChoice& choice) {
    const float severity = Fraction(choice.severity);
    Filter filter;
    switch (choice.vision) {
    case Vision::Normal: break;
    case Vision::Protan: filter.plane1 = filter.plane2 = Machado(kMachadoProtan, severity); break;
    case Vision::Deutan: filter.plane1 = filter.plane2 = Machado(kMachadoDeutan, severity); break;
    case Vision::Tritan:
        // Brettel's model is for dichromacy only; a blend with the original stands for the milder degrees.
        filter.plane1 = Lerp(kIdentity, kBrettelTritan1, severity);
        filter.plane2 = Lerp(kIdentity, kBrettelTritan2, severity);
        filter.normal = kBrettelTritanNormal;
        break;
    case Vision::Achroma:
        filter.plane1 = filter.plane2 = kLuminance;
        break;
    }
    if (choice.mode == Mode::Correct && CanCorrect(choice.vision)) {
        filter.correct = true;
        filter.redistribution = Redistribution(choice.vision);
    }
    return filter;
}

Mat3 MakeSingleMatrix(const FilterChoice& choice) {
    const Filter filter = MakeFilter(choice);
    const Mat3 simulation =
        choice.vision == Vision::Tritan ? Machado(kMachadoTritan, Fraction(choice.severity)) : filter.plane1;
    if (!filter.correct) return simulation;
    // rgb + D (rgb - S rgb) = (I + D (I - S)) rgb
    Mat3 result = kIdentity;
    for (int row = 0; row < 3; ++row)
        for (int column = 0; column < 3; ++column)
            for (int k = 0; k < 3; ++k)
                result.m[row][column] +=
                    filter.redistribution.m[row][k] * (kIdentity.m[k][column] - simulation.m[k][column]);
    return result;
}

void ApplyFilter(std::span<uint8_t> bgra, const Filter& filter) {
    const TransferTables& tables = TransferTables::Get();
    for (size_t i = 0; i + 3 < bgra.size(); i += 4) {
        const Vec3 rgb{tables.Decoded(bgra[i + 2]), tables.Decoded(bgra[i + 1]), tables.Decoded(bgra[i])};
        const float side = rgb[0] * filter.normal[0] + rgb[1] * filter.normal[1] + rgb[2] * filter.normal[2];
        Vec3 out = (side >= 0 ? filter.plane1 : filter.plane2) * rgb;
        if (filter.correct) {
            const Vec3 shift = filter.redistribution * Vec3{rgb[0] - out[0], rgb[1] - out[1], rgb[2] - out[2]};
            out = {rgb[0] + shift[0], rgb[1] + shift[1], rgb[2] + shift[2]};
        }
        bgra[i + 2] = tables.Encoded(out[0]);
        bgra[i + 1] = tables.Encoded(out[1]);
        bgra[i] = tables.Encoded(out[2]);
    }
}
