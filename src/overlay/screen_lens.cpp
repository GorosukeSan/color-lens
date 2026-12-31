#include "overlay/screen_lens.h"

#include <windows.h>

#include <magnification.h>

namespace {

bool Apply(const Mat3& matrix) {
    // Windows multiplies row vectors, so the matrix is transposed. It works on the encoded values: applying a matrix
    // meant for linear light is the approximation of this mode.
    MAGCOLOREFFECT effect{};
    for (int row = 0; row < 3; ++row)
        for (int column = 0; column < 3; ++column) effect.transform[row][column] = matrix.m[column][row];
    effect.transform[3][3] = 1;
    effect.transform[4][4] = 1;
    return MagSetFullscreenColorEffect(&effect) != FALSE;
}

} // namespace

bool ScreenLens::Start(const Mat3& matrix, std::string& error) {
    Stop();
    if (!MagInitialize()) {
        error = "the Windows magnification service is not available";
        return false;
    }
    if (!Apply(matrix)) {
        MagUninitialize();
        error = "Windows refused the full-screen color effect";
        return false;
    }
    running_ = true;
    return true;
}

void ScreenLens::Stop() {
    if (!running_) return;
    Apply(kIdentity);
    MagUninitialize();
    running_ = false;
}

void ScreenLens::SetMatrix(const Mat3& matrix) {
    if (running_) Apply(matrix);
}
