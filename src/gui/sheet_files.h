#pragma once
#include <windows.h>

#include <string>
#include <vector>

#include "image/sheet.h"

// Comparison sheets as files, with names that fit the source.

enum class ExistingSheet { Keep, Replace }; // Keep adds a number to the new name

struct SheetOutcome {
    int made = 0;
    std::wstring lastSheet;
    std::string error;    // of the last failure; other pictures may have succeeded
    std::wstring failed;  // the name of that picture
    std::wstring Message() const;
};

SheetOutcome SheetsFromFiles(const std::vector<std::wstring>& paths, const SheetOptions& options, ExistingSheet existing);
SheetOutcome SheetFromWindow(HWND window, const SheetOptions& options);
