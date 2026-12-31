#pragma once
#include <windows.h>

#include <commctrl.h>

#include "color/color_pair.h"
#include "color/vision.h"

struct Settings {
    FilterChoice choice;
    bool screen = false;
    bool compare = false;
    bool sheetCorrections = false;
    bool openSheet = true;
    ColorPair pair{0xD23B2F, 0x3F8F3A};
    WORD shortcut = MAKEWORD('L', HOTKEYF_CONTROL | HOTKEYF_ALT); // 0 = none

    bool operator==(const Settings&) const = default;
};

Settings LoadSettings();                // the standard value for whatever is missing or out of range
bool SaveSettings(const Settings& settings);
