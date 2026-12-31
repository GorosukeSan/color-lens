#include "gui/view.h"

#include <initguid.h>
#include <oleacc.h>
#include <shellapi.h>
#include <uxtheme.h>
#include <winrt/base.h>

#include <algorithm>
#include <array>
#include <format>
#include <iterator>

#include "gui/ids.h"

namespace {

constexpr DWORD kFirstOfGroup = WS_GROUP | WS_TABSTOP;

enum WindowColumn { kTitleColumn, kProcessColumn, kFilterColumn };
// In a list with images the first column keeps room for one in front of every text. So that column has no width; it holds
// the names of the rows for screen readers, and the visible names are in the next one.
enum PairColumn { kRowNameColumn, kVisionColumn, kSeenAColumn, kSeenBColumn, kDifferenceColumn, kRatingColumn };

// A name for screen readers, for the controls that have no text of their own.
void SetAccessibleName(HWND control, const wchar_t* name) {
    winrt::com_ptr<IAccPropServices> services;
    if (SUCCEEDED(CoCreateInstance(CLSID_AccPropServices, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(services.put()))))
        services->SetHwndPropStr(control, static_cast<DWORD>(OBJID_CLIENT), static_cast<DWORD>(CHILDID_SELF), PROPID_ACC_NAME, name);
}

void AddColumn(HWND list, int index, const wchar_t* text, int format = LVCFMT_LEFT) {
    LVCOLUMNW column{};
    column.mask = LVCF_TEXT | LVCF_FMT;
    column.fmt = format;
    column.pszText = const_cast<wchar_t*>(text);
    ListView_InsertColumn(list, index, &column);
}

void AddRow(HWND list, int row, const wchar_t* text) {
    LVITEMW item{};
    item.mask = LVIF_TEXT | LVIF_IMAGE;
    item.iItem = row;
    item.pszText = const_cast<wchar_t*>(text);
    item.iImage = I_IMAGENONE;
    ListView_InsertItem(list, &item);
}

constexpr int kNoImage = -1; // unlike I_IMAGENONE this leaves no gap in front of the text

void SetCell(HWND list, int row, int column, const std::wstring& text, int image = kNoImage) {
    LVITEMW item{};
    item.mask = LVIF_TEXT | LVIF_IMAGE;
    item.iItem = row;
    item.iSubItem = column;
    item.pszText = const_cast<wchar_t*>(text.c_str());
    item.iImage = image;
    ListView_SetItem(list, &item);
}

std::wstring CellText(HWND list, int row, int column) {
    wchar_t text[64] = L"";
    ListView_GetItemText(list, row, column, text, ARRAYSIZE(text));
    return text;
}

const wchar_t* DegreeName(int severity) {
    if (severity == 0) return L"normal";
    return severity < 100 ? L"anomalous" : L"dichromacy";
}

COLORREF ToColorRef(Rgb color) { return RGB(color >> 16 & 255, color >> 8 & 255, color & 255); }

} // namespace

HWND View::Add(const wchar_t* windowClass, const wchar_t* text, DWORD style, int id, DWORD extendedStyle) {
    return CreateWindowExW(extendedStyle, windowClass, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 0, 0, window_,
                           reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), GetModuleHandleW(nullptr), nullptr);
}

HWND View::AddList(int id, const wchar_t* accessibleName, DWORD style) {
    const HWND list = Add(WC_LISTVIEWW, L"", LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | kFirstOfGroup | style, id,
                          WS_EX_CLIENTEDGE);
    ListView_SetExtendedListViewStyle(list, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_LABELTIP | LVS_EX_SUBITEMIMAGES);
    SetWindowTheme(list, L"Explorer", nullptr);
    SetAccessibleName(list, accessibleName);
    return list;
}

// The order of creation is the order of the Tab key.
void View::Create(HWND window) {
    window_ = window;

    Add(WC_BUTTONW, L"Target", BS_GROUPBOX, kTargetGroup);
    Add(WC_BUTTONW, L"&Window", BS_AUTORADIOBUTTON | kFirstOfGroup, kTargetWindow);
    Add(WC_BUTTONW, L"Whole scr&een", BS_AUTORADIOBUTTON, kTargetScreen);
    const HWND windows = AddList(kWindowList, L"Windows", 0);
    AddColumn(windows, kTitleColumn, L"Title");
    AddColumn(windows, kProcessColumn, L"Process");
    AddColumn(windows, kFilterColumn, L"Filter");
    Add(WC_BUTTONW, L"&Refresh", BS_PUSHBUTTON | kFirstOfGroup, kRefresh);
    Add(WC_BUTTONW, L"Pick in &3 seconds", BS_PUSHBUTTON | kFirstOfGroup, kPick);

    constexpr std::array kVisionTexts{L"&None", L"&Protan", L"&Deutan", L"&Tritan", L"Ac&hromatopsia"};
    static_assert(kVisionTexts.size() == kVisions.size());
    Add(WC_BUTTONW, L"Vision type", BS_GROUPBOX | WS_GROUP, kVisionGroup);
    for (size_t i = 0; i < kVisionTexts.size(); ++i)
        Add(WC_BUTTONW, kVisionTexts[i], BS_AUTORADIOBUTTON | (i == 0 ? kFirstOfGroup : 0), kVisionFirst + static_cast<int>(i));

    Add(WC_BUTTONW, L"Mode", BS_GROUPBOX | WS_GROUP, kModeGroup);
    Add(WC_BUTTONW, L"Si&mulate", BS_AUTORADIOBUTTON | kFirstOfGroup, kSimulate);
    Add(WC_BUTTONW, L"&Correct", BS_AUTORADIOBUTTON, kCorrect);
    Add(WC_STATICW, L"Se&verity:", SS_LEFT | WS_GROUP, kSeverityLabel);
    Add(WC_STATICW, L"", SS_LEFT | SS_NOPREFIX, kSeverityValue);
    const HWND severity = Add(TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_AUTOTICKS | kFirstOfGroup, kSeverity);
    SendMessageW(severity, TBM_SETRANGE, FALSE, MAKELPARAM(0, 100));
    SendMessageW(severity, TBM_SETPAGESIZE, 0, 10);
    SendMessageW(severity, TBM_SETTICFREQ, 10, 0);
    SetAccessibleName(severity, L"Severity in percent");
    Add(WC_BUTTONW, L"Keep the &left half unfiltered", BS_AUTOCHECKBOX | kFirstOfGroup, kCompare);

    Add(WC_BUTTONW, L"&Start", BS_DEFPUSHBUTTON | kFirstOfGroup, kStart);
    Add(WC_BUTTONW, L"St&op", BS_PUSHBUTTON | kFirstOfGroup, kStop);
    Add(WC_STATICW, L"Shortcut &key:", SS_LEFT | WS_GROUP, kShortcutLabel);
    const HWND shortcut = Add(HOTKEY_CLASSW, L"", kFirstOfGroup, kShortcut, WS_EX_CLIENTEDGE);
    // A bare letter would be taken away from every other program.
    SendMessageW(shortcut, HKM_SETRULES, HKCOMB_NONE | HKCOMB_S, MAKELPARAM(HOTKEYF_CONTROL | HOTKEYF_ALT, 0));
    SetAccessibleName(shortcut, L"Shortcut key for start and stop");

    Add(WC_BUTTONW, L"Two-color check", BS_GROUPBOX | WS_GROUP, kPairGroup);
    Add(WC_BUTTONW, L"Color &A\u2026", BS_PUSHBUTTON | kFirstOfGroup, kColorA);
    Add(WC_BUTTONW, L"Color &B\u2026", BS_PUSHBUTTON | kFirstOfGroup, kColorB);
    const HWND pair = AddList(kPairList, L"The two colors with each vision type", LVS_NOSORTHEADER);
    AddColumn(pair, kRowNameColumn, L"");
    AddColumn(pair, kVisionColumn, L"Vision type");
    AddColumn(pair, kSeenAColumn, L"A");
    AddColumn(pair, kSeenBColumn, L"B");
    AddColumn(pair, kDifferenceColumn, L"Difference", LVCFMT_RIGHT);
    AddColumn(pair, kRatingColumn, L"Rating");
    const HWND header = ListView_GetHeader(pair); // the columns fit exactly, and the first one stays shut
    SetWindowLongW(header, GWL_STYLE, GetWindowLongW(header, GWL_STYLE) | HDS_NOSIZING);
    for (const Vision vision : kVisions) {
        const wchar_t* name = vision == Vision::Normal ? L"Original" : VisionName(vision);
        AddRow(pair, static_cast<int>(vision), name);
        SetCell(pair, static_cast<int>(vision), kVisionColumn, name);
    }

    Add(WC_BUTTONW, L"Comparison sheet", BS_GROUPBOX | WS_GROUP, kSheetGroup);
    Add(WC_BUTTONW, L"From ima&ge\u2026", BS_PUSHBUTTON | kFirstOfGroup, kSheetFromImage);
    Add(WC_BUTTONW, L"&From selected window", BS_PUSHBUTTON | kFirstOfGroup, kSheetFromWindow);
    Add(WC_BUTTONW, L"&Include corrections", BS_AUTOCHECKBOX | kFirstOfGroup, kSheetCorrections);
    Add(WC_BUTTONW, L"Open the res&ult", BS_AUTOCHECKBOX | kFirstOfGroup, kSheetOpen);
    Add(WC_STATICW, L"You can also drop image files on this window.", SS_LEFT | WS_GROUP, kSheetHint);

    Add(STATUSCLASSNAMEW, L"", SBARS_SIZEGRIP | SBARS_TOOLTIPS | CCS_BOTTOM | WS_GROUP, kStatusBar);
    SetStatusParts(0); // both parts have to exist before they can hold a text
    DragAcceptFiles(window, TRUE);
}

void View::ApplyScale(UINT dpi) {
    dpi_ = dpi;
    NONCLIENTMETRICSW metrics{sizeof(metrics)};
    SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0, dpi);
    Font font(CreateFontIndirectW(&metrics.lfMessageFont));
    EnumChildWindows(
        window_,
        [](HWND control, LPARAM newFont) -> BOOL {
            SendMessageW(control, WM_SETFONT, static_cast<WPARAM>(newFont), FALSE);
            return TRUE;
        },
        reinterpret_cast<LPARAM>(font.get()));
    font_ = std::move(font); // the old one goes only now, when no control uses it any more
    units_ = MeasureDialogUnits(font_.get());
}

void View::Arrange() {
    RECT client;
    GetClientRect(window_, &client);
    SendMessageW(Control(kStatusBar), WM_SIZE, 0, 0);
    SetStatusParts(client.right - units_.X(60));

    const auto placements = ArrangeControls(units_, {client.right, client.bottom - StatusBarHeight()});
    HDWP batch = BeginDeferWindowPos(static_cast<int>(placements.size()));
    for (const auto& [id, r] : placements)
        batch = DeferWindowPos(batch, Control(id), nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top,
                               SWP_NOZORDER | SWP_NOACTIVATE);
    EndDeferWindowPos(batch);
    SetColumnWidths();
    // Group boxes do not paint what lies inside them, so the window does it for all.
    RedrawWindow(window_, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}

void View::SetStatusParts(int messageWidth) {
    const int parts[] = {messageWidth, -1};
    SendMessageW(Control(kStatusBar), SB_SETPARTS, ARRAYSIZE(parts), reinterpret_cast<LPARAM>(parts));
}

void View::SetColumnWidths() {
    // The width of a scroll bar stays free, whether there is one or not: the columns never move.
    const auto room = [&](HWND list) {
        RECT r;
        GetWindowRect(list, &r);
        return static_cast<int>(r.right - r.left) - GetSystemMetricsForDpi(SM_CXVSCROLL, dpi_) -
               2 * GetSystemMetricsForDpi(SM_CXEDGE, dpi_);
    };
    const HWND windows = Control(kWindowList);
    const int process = units_.X(80), filter = units_.X(30);
    ListView_SetColumnWidth(windows, kProcessColumn, process);
    ListView_SetColumnWidth(windows, kFilterColumn, filter);
    ListView_SetColumnWidth(windows, kTitleColumn, room(windows) - process - filter);

    const HWND pair = Control(kPairList);
    const int seen = units_.X(48), difference = units_.X(43), rating = units_.X(68);
    ListView_SetColumnWidth(pair, kRowNameColumn, 0);
    ListView_SetColumnWidth(pair, kSeenAColumn, seen);
    ListView_SetColumnWidth(pair, kSeenBColumn, seen);
    ListView_SetColumnWidth(pair, kDifferenceColumn, difference);
    ListView_SetColumnWidth(pair, kRatingColumn, rating);
    // This list never scrolls.
    ListView_SetColumnWidth(pair, kVisionColumn,
                            room(pair) + GetSystemMetricsForDpi(SM_CXVSCROLL, dpi_) - 2 * seen - difference - rating);
}

void View::ForwardToControls(UINT message, WPARAM wParam, LPARAM lParam) const {
    for (HWND control = GetWindow(window_, GW_CHILD); control; control = GetWindow(control, GW_HWNDNEXT))
        SendMessageW(control, message, wParam, lParam);
}

int View::StatusBarHeight() const {
    RECT r;
    GetWindowRect(Control(kStatusBar), &r);
    return r.bottom - r.top;
}

SIZE View::WindowSizeFor(SIZE content) const {
    RECT r{0, 0, content.cx, content.cy + StatusBarHeight()};
    AdjustWindowRectExForDpi(&r, GetWindowLongW(window_, GWL_STYLE), FALSE, GetWindowLongW(window_, GWL_EXSTYLE), dpi_);
    return {r.right - r.left, r.bottom - r.top};
}

SIZE View::MinimumWindowSize() const { return WindowSizeFor(MinimumContentSize(units_)); }
SIZE View::StandardWindowSize() const { return WindowSizeFor(StandardContentSize(units_)); }

void View::SetTargetIsScreen(bool screen) {
    SetChecked(kTargetWindow, !screen);
    SetChecked(kTargetScreen, screen);
}

void View::SetWindows(const std::vector<WindowInfo>& windows, HWND selected) {
    const HWND list = Control(kWindowList);
    const int top = ListView_GetTopIndex(list);
    windows_ = windows;
    SendMessageW(list, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(list);
    int selectedRow = -1;
    for (int row = 0; row < static_cast<int>(windows_.size()); ++row) {
        AddRow(list, row, windows_[row].title.c_str());
        SetCell(list, row, kProcessColumn, windows_[row].process);
        if (windows_[row].handle == selected) selectedRow = row;
    }
    if (top > 0) {
        // Scrolls down first, so that the row that was at the top ends up there again.
        ListView_EnsureVisible(list, static_cast<int>(windows_.size()) - 1, FALSE);
        ListView_EnsureVisible(list, std::min(top, static_cast<int>(windows_.size()) - 1), FALSE);
    }
    if (selectedRow >= 0) {
        ListView_SetItemState(list, selectedRow, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
        ListView_EnsureVisible(list, selectedRow, FALSE);
    }
    SendMessageW(list, WM_SETREDRAW, TRUE, 0);
    RedrawWindow(list, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
}

HWND View::SelectedWindow() const {
    const int row = ListView_GetNextItem(Control(kWindowList), -1, LVNI_SELECTED);
    return row >= 0 && row < static_cast<int>(windows_.size()) ? windows_[row].handle : nullptr;
}

void View::MarkFiltered(HWND window) {
    const HWND list = Control(kWindowList);
    for (int row = 0; row < static_cast<int>(windows_.size()); ++row) {
        const wchar_t* mark = window && windows_[row].handle == window ? L"On" : L"";
        if (CellText(list, row, kFilterColumn) != mark) SetCell(list, row, kFilterColumn, mark);
    }
}

void View::SetChoice(const FilterChoice& choice) {
    for (const Vision vision : kVisions) SetChecked(kVisionFirst + static_cast<int>(vision), vision == choice.vision);
    const int visionButton = kVisionFirst + static_cast<int>(choice.vision);
    SetChecked(kSimulate, choice.mode == Mode::Simulate);
    SetChecked(kCorrect, choice.mode == Mode::Correct);
    if (Severity() != choice.severity) SendMessageW(Control(kSeverity), TBM_SETPOS, TRUE, choice.severity);
    SetDlgItemTextW(window_, kSeverityValue,
                    std::format(L"{}% ({})", choice.severity, DegreeName(choice.severity)).c_str());
    Enable(kCorrect, CanCorrect(choice.vision), visionButton);
    for (const int id : {kSeverityLabel, kSeverityValue, kSeverity}) Enable(id, HasSeverity(choice.vision), visionButton);
}

void View::SetCompare(bool compare, bool available) {
    SetChecked(kCompare, compare);
    Enable(kCompare, available, kWindowList);
}

void View::Enable(int id, bool enabled, int heir) {
    // A disabled control must not keep the focus, or the keyboard would lead nowhere.
    if (!enabled && GetFocus() == Control(id)) SendMessageW(window_, WM_NEXTDLGCTL, reinterpret_cast<WPARAM>(Control(heir)), TRUE);
    EnableWindow(Control(id), enabled);
}

int View::Severity() const { return static_cast<int>(SendMessageW(Control(kSeverity), TBM_GETPOS, 0, 0)); }

bool View::Checked(int id) const { return SendMessageW(Control(id), BM_GETCHECK, 0, 0) == BST_CHECKED; }

void View::SetChecked(int id, bool checked) {
    // Sent even without a change: this message also makes the checked one of a group its only Tab stop. With a second Tab
    // stop the Tab key would select that one, because a radio button is clicked when it gets the focus.
    SendMessageW(Control(id), BM_SETCHECK, checked ? BST_CHECKED : BST_UNCHECKED, 0);
}

WORD View::Shortcut() const { return LOWORD(SendMessageW(Control(kShortcut), HKM_GETHOTKEY, 0, 0)); }
void View::SetShortcut(WORD shortcut) { SendMessageW(Control(kShortcut), HKM_SETHOTKEY, shortcut, 0); }
bool View::ShortcutHasFocus() const { return GetFocus() == Control(kShortcut); }

void View::SetRunning(bool running) {
    const int enabled = running ? kStop : kStart, disabled = running ? kStart : kStop;
    Enable(enabled, true, 0);
    Enable(disabled, false, enabled);
    SendMessageW(window_, DM_SETDEFID, enabled, 0);
    Enable(kTargetWindow, !running, kStop);
    Enable(kTargetScreen, !running, kStop);
    SendMessageW(Control(kStatusBar), SB_SETTEXTW, 1, reinterpret_cast<LPARAM>(running ? L"Filter: on" : L"Filter: off"));
}

void View::SetStatus(const std::wstring& text) {
    SendMessageW(Control(kStatusBar), SB_SETTEXTW, 0, reinterpret_cast<LPARAM>(text.c_str()));
    SendMessageW(Control(kStatusBar), SB_SETTIPTEXTW, 0, reinterpret_cast<LPARAM>(text.c_str())); // for text that is cut off
}

View::ImageList View::MakeSwatches(const std::vector<Rgb>& colors) const {
    const int size = GetSystemMetricsForDpi(SM_CXSMICON, dpi_);
    const int border = std::max(1, MulDiv(1, dpi_, USER_DEFAULT_SCREEN_DPI));
    ImageList list(ImageList_Create(size, size, ILC_COLOR24, static_cast<int>(colors.size()), 0));
    const HDC screen = GetDC(nullptr);
    const HDC dc = CreateCompatibleDC(screen);
    for (const Rgb color : colors) {
        const HBITMAP bitmap = CreateCompatibleBitmap(screen, size, size);
        const HGDIOBJ old = SelectObject(dc, bitmap);
        RECT r{0, 0, size, size};
        FillRect(dc, &r, GetSysColorBrush(COLOR_WINDOWTEXT));
        InflateRect(&r, -border, -border);
        SetDCBrushColor(dc, ToColorRef(color));
        FillRect(dc, &r, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        SelectObject(dc, old);
        ImageList_Add(list.get(), bitmap, nullptr);
        DeleteObject(bitmap);
    }
    DeleteDC(dc);
    ReleaseDC(nullptr, screen);
    return list;
}

void View::SetPair(const ColorPair& pair, int severity) {
    const Rgb chosen[] = {pair.a, pair.b};
    for (int i = 0; i < 2; ++i) {
        ImageList swatch = MakeSwatches({chosen[i]});
        const int inset = units_.X(2);
        BUTTON_IMAGELIST image{swatch.get(), {inset, 0, 0, 0}, BUTTON_IMAGELIST_ALIGN_LEFT};
        SendMessageW(Control(kColorA + i), BCM_SETIMAGELIST, 0, reinterpret_cast<LPARAM>(&image));
        buttonSwatches_[i] = std::move(swatch);
    }

    std::vector<PairComparison> results;
    std::vector<Rgb> colors;
    for (const Vision vision : kVisions) {
        results.push_back(ComparePair(pair, vision, severity));
        colors.push_back(results.back().seen.a);
        colors.push_back(results.back().seen.b);
    }
    const HWND list = Control(kPairList);
    ImageList swatches = MakeSwatches(colors);
    SendMessageW(list, WM_SETREDRAW, FALSE, 0);
    ListView_SetImageList(list, swatches.get(), LVSIL_SMALL);
    pairSwatches_ = std::move(swatches);
    for (int row = 0; row < static_cast<int>(results.size()); ++row) {
        const PairComparison& result = results[row];
        SetCell(list, row, kSeenAColumn, std::format(L"#{:06X}", result.seen.a), row * 2);
        SetCell(list, row, kSeenBColumn, std::format(L"#{:06X}", result.seen.b), row * 2 + 1);
        SetCell(list, row, kDifferenceColumn, std::format(L"{:.1f}", result.difference));
        SetCell(list, row, kRatingColumn, result.rating);
    }
    SendMessageW(list, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(list, nullptr, TRUE);
}
