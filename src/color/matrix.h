#pragma once
#include <array>

using Vec3 = std::array<float, 3>;

struct Mat3 {
    float m[3][3];
};

inline constexpr Mat3 kIdentity{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
inline constexpr Mat3 kZero{};

constexpr Mat3 Lerp(const Mat3& a, const Mat3& b, float t) {
    Mat3 result{};
    for (int row = 0; row < 3; ++row)
        for (int column = 0; column < 3; ++column)
            result.m[row][column] = a.m[row][column] + (b.m[row][column] - a.m[row][column]) * t;
    return result;
}

constexpr Vec3 operator*(const Mat3& a, const Vec3& v) {
    Vec3 result{};
    for (int row = 0; row < 3; ++row) result[row] = a.m[row][0] * v[0] + a.m[row][1] * v[1] + a.m[row][2] * v[2];
    return result;
}
