#pragma once
#include <string>

#include "color/matrix.h"

// A color effect over the whole screen, through the Magnification API of Windows.
class ScreenLens {
public:
    ScreenLens() = default;
    ~ScreenLens() { Stop(); }
    ScreenLens(const ScreenLens&) = delete;
    ScreenLens& operator=(const ScreenLens&) = delete;

    bool Start(const Mat3& matrix, std::string& error);
    void Stop();
    void SetMatrix(const Mat3& matrix);
    bool Running() const { return running_; }

private:
    bool running_ = false;
};
