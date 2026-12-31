#include "gui/sheet_files.h"

#include "core/files.h"
#include "core/text.h"
#include "core/windows_list.h"
#include "overlay/capture.h"

namespace {

bool Exists(const std::wstring& path) { return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES; }

std::wstring UnusedName(const std::wstring& path) {
    std::wstring candidate = path;
    for (int number = 2; Exists(candidate); ++number)
        candidate = WithoutExtension(path) + L" (" + std::to_wstring(number) + L").png";
    return candidate;
}

bool Save(const Image& picture, const SheetOptions& options, const std::wstring& path, SheetOutcome& outcome) {
    Sheet sheet;
    if (!MakeSheet(picture, options, sheet, outcome.error) || !SavePng(path, sheet.image, outcome.error)) return false;
    ++outcome.made;
    outcome.lastSheet = path;
    return true;
}

// Whether a file can be created in the folder of this path.
bool IsWritable(const std::wstring& path) {
    const std::wstring probe = path + L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    const HANDLE file = CreateFileW(probe.c_str(), GENERIC_WRITE | DELETE, 0, nullptr, CREATE_NEW, FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    CloseHandle(file);
    return true;
}

} // namespace

std::wstring SheetOutcome::Message() const {
    std::wstring text;
    if (!failed.empty()) text = L"No sheet for " + failed + L": " + Wide(error) + L". ";
    if (made == 1) text += L"Sheet saved: " + lastSheet;
    else if (made > 1) text += std::to_wstring(made) + L" sheets saved, the last one: " + lastSheet;
    return text;
}

SheetOutcome SheetsFromFiles(const std::vector<std::wstring>& paths, const SheetOptions& options, ExistingSheet existing) {
    SheetOutcome outcome;
    for (const std::wstring& path : paths) {
        std::wstring target = SheetPath(FullPath(path));
        if (!IsWritable(target)) target = PicturesDirectory() + L"\\" + FileName(target);
        if (existing == ExistingSheet::Keep) target = UnusedName(target);
        Image picture;
        if (!LoadImageFile(path, picture, outcome.error) || !Save(picture, options, target, outcome)) outcome.failed = FileName(path);
    }
    return outcome;
}

SheetOutcome SheetFromWindow(HWND window, const SheetOptions& options) {
    SheetOutcome outcome;
    Image picture;
    const std::wstring target = UnusedName(PicturesDirectory() + L"\\" + TimeStamp() + L"_window.cvd.png");
    if (!CaptureWindow(window, picture, outcome.error) || !Save(picture, options, target, outcome))
        outcome.failed = WindowTitle(window);
    return outcome;
}
