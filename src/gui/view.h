#pragma once
#include <windows.h>

#include <commctrl.h>

#include <memory>
#include <string>
#include <type_traits>
#include <vector>

#include "color/color_pair.h"
#include "color/vision.h"
#include "core/windows_list.h"
#include "gui/layout.h"

// The controls of the main window: creates them, keeps them in place, shows values and reads them back. What the values
// do is up to the application (app.h).
class View {
public:
    void Create(HWND window);

    void Arrange();              // for the present size of the window
    void ApplyScale(UINT dpi);   // new font and swatches; follow with Arrange
    void ForwardToControls(UINT message, WPARAM wParam, LPARAM lParam) const;
    SIZE MinimumWindowSize() const;
    SIZE StandardWindowSize() const;

    void SetTargetIsScreen(bool screen);
    void SetWindows(const std::vector<WindowInfo>& windows, HWND selected);
    HWND SelectedWindow() const;
    void MarkFiltered(HWND window); // "On" in the row of this window, nowhere for null

    void SetChoice(const FilterChoice& choice);
    void SetCompare(bool compare, bool available);
    int Severity() const;

    bool Checked(int id) const;
    void SetChecked(int id, bool checked);

    WORD Shortcut() const; // as HKM_GETHOTKEY gives it: virtual key, and HOTKEYF_ modifiers in the high byte
    void SetShortcut(WORD shortcut);
    bool ShortcutHasFocus() const;

    void SetRunning(bool running);
    void SetStatus(const std::wstring& text);
    void SetPair(const ColorPair& pair, int severity);

private:
    struct FontDeleter {
        void operator()(HFONT font) const { DeleteObject(font); }
    };
    struct ImageListDeleter {
        void operator()(HIMAGELIST list) const { ImageList_Destroy(list); }
    };
    using Font = std::unique_ptr<std::remove_pointer_t<HFONT>, FontDeleter>;
    using ImageList = std::unique_ptr<std::remove_pointer_t<HIMAGELIST>, ImageListDeleter>;

    HWND Control(int id) const { return GetDlgItem(window_, id); }
    HWND Add(const wchar_t* windowClass, const wchar_t* text, DWORD style, int id, DWORD extendedStyle = 0);
    HWND AddList(int id, const wchar_t* accessibleName, DWORD style);
    void Enable(int id, bool enabled, int heir); // heir: gets the focus when a disabled control had it
    void SetStatusParts(int messageWidth);
    void SetColumnWidths();
    ImageList MakeSwatches(const std::vector<Rgb>& colors) const;
    SIZE WindowSizeFor(SIZE content) const;
    int StatusBarHeight() const;

    HWND window_ = nullptr;
    UINT dpi_ = USER_DEFAULT_SCREEN_DPI;
    Font font_;
    DialogUnits units_;
    std::vector<WindowInfo> windows_;
    ImageList pairSwatches_;
    ImageList buttonSwatches_[2];
};
