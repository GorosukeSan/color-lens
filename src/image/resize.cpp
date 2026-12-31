#include <algorithm>
#include <cmath>

#include "image/image.h"

namespace {

uint8_t ToByte(double value) { return static_cast<uint8_t>(std::clamp(value + 0.5, 0.0, 255.0)); }

void Bilinear(const Image& source, Image& target, double scaleX, double scaleY) {
    for (int y = 0; y < target.height; ++y) {
        const double fy = std::clamp((y + 0.5) * scaleY - 0.5, 0.0, source.height - 1.0);
        const int y0 = static_cast<int>(fy), y1 = std::min(y0 + 1, source.height - 1);
        const double ay = fy - y0;
        uint8_t* out = target.Row(y);
        for (int x = 0; x < target.width; ++x) {
            const double fx = std::clamp((x + 0.5) * scaleX - 0.5, 0.0, source.width - 1.0);
            const int x0 = static_cast<int>(fx), x1 = std::min(x0 + 1, source.width - 1);
            const double ax = fx - x0;
            for (int c = 0; c < 4; ++c) {
                const double top = source.Row(y0)[x0 * 4 + c] * (1 - ax) + source.Row(y0)[x1 * 4 + c] * ax;
                const double bottom = source.Row(y1)[x0 * 4 + c] * (1 - ax) + source.Row(y1)[x1 * 4 + c] * ax;
                *out++ = ToByte(top * (1 - ay) + bottom * ay);
            }
        }
    }
}

void AreaAverage(const Image& source, Image& target, double scaleX, double scaleY) {
    for (int y = 0; y < target.height; ++y) {
        const double top = y * scaleY, bottom = (y + 1) * scaleY;
        uint8_t* out = target.Row(y);
        for (int x = 0; x < target.width; ++x) {
            const double left = x * scaleX, right = (x + 1) * scaleX;
            double sum[4] = {}, total = 0;
            for (int sy = static_cast<int>(top); sy < std::min(static_cast<int>(std::ceil(bottom)), source.height); ++sy) {
                const double coveredY = std::min(bottom, sy + 1.0) - std::max(top, static_cast<double>(sy));
                const uint8_t* row = source.Row(sy);
                for (int sx = static_cast<int>(left); sx < std::min(static_cast<int>(std::ceil(right)), source.width); ++sx) {
                    const double covered = coveredY * (std::min(right, sx + 1.0) - std::max(left, static_cast<double>(sx)));
                    for (int c = 0; c < 4; ++c) sum[c] += row[sx * 4 + c] * covered;
                    total += covered;
                }
            }
            for (int c = 0; c < 4; ++c) *out++ = ToByte(sum[c] / total);
        }
    }
}

} // namespace

Image Resize(const Image& source, int width, int height) {
    if (width == source.width && height == source.height) return source;
    Image target = Image::Blank(width, height);
    const double scaleX = static_cast<double>(source.width) / width;
    const double scaleY = static_cast<double>(source.height) / height;
    if (scaleX <= 1.0 && scaleY <= 1.0) Bilinear(source, target, scaleX, scaleY);
    else AreaAverage(source, target, scaleX, scaleY);
    return target;
}
