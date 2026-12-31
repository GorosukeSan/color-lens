#include "gui/app.h"

#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
#include <format>
#include <memory>
#include <utility>

#include "color/filter.h"
#include "core/gui_channel.h"
#include "core/text.h"
#include "gui/ids.h"
#include "gui/resource.h"

namespace {

enum AppMessage : UINT {
    kRunCommandLine = WM_APP + 1, // lParam: std::wstring*, owned by the receiver
    kRunControl,                  // wParam: id of the control
    kTargetClosed,
    kDrawingFailed,
};
enum Timer : UINT_PTR { kPickTimer = 1, kSaveTimer, kStateTimer };

constexpr int kShortcutId = 1;
constexpr int kPickSeconds = 3;
constexpr UINT kSaveDelay = 300;
constexpr UINT kSaveRetryDelay = 2000;
constexpr UINT kStateRetryDelay = 200;
constexpr wchar_t kReady[] = L"Choose a target and a vision type, then Start.";

std::wstring Describe(const WindowInfo& window) {
    return window.process.empty() ? window.title : window.title + L" (" + window.process + L")";
}

RECT WorkArea(HWND window) {
    MONITORINFO monitor{sizeof(monitor)};
    GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor);
    return monitor.rcWork;
}

UINT ShortcutModifiers(WORD shortcut) {
    const BYTE flags = HIBYTE(shortcut);
    return (flags & HOTKEYF_CONTROL ? MOD_CONTROL : 0) | (flags & HOTKEYF_ALT ? MOD_ALT : 0) |
           (flags & HOTKEYF_SHIFT ? MOD_SHIFT : 0) | MOD_NOREPEAT;
}

class WaitCursor {
public:
    WaitCursor() : previous_(SetCursor(LoadCursorW(nullptr, IDC_WAIT))) {}
    ~WaitCursor() { SetCursor(previous_); }
    WaitCursor(const WaitCursor&) = delete;
    WaitCursor& operator=(const WaitCursor&) = delete;

private:
    HCURSOR previous_;
};

std::vector<std::wstring> DroppedFiles(HDROP drop) {
    std::vector<std::wstring> files(DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0));
    for (UINT i = 0; i < files.size(); ++i) {
        files[i].resize(DragQueryFileW(drop, i, nullptr, 0));
        DragQueryFileW(drop, i, files[i].data(), static_cast<UINT>(files[i].size()) + 1);
    }
    DragFinish(drop);
    return files;
}

} // namespace

// --- the window ---------------------------------------------------------------------------------------------------

int App::Run(HINSTANCE instance, int showCommand) {
    WNDCLASSEXW windowClass{sizeof(windowClass)};
    const std::wstring className = GuiWindowClass();
    windowClass.lpfnWndProc = WindowProcedure;
    windowClass.cbWndExtra = DLGWINDOWEXTRA; // DefDlgProc keeps the focus and the default button there
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.hbrBackground = GetSysColorBrush(COLOR_3DFACE);
    windowClass.lpszClassName = className.c_str();
    const auto icon = [&](int metric) {
        const int size = GetSystemMetricsForDpi(metric, GetDpiForSystem());
        return static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, size, size, LR_SHARED));
    };
    windowClass.hIcon = icon(SM_CXICON);
    windowClass.hIconSm = icon(SM_CXSMICON);
    RegisterClassExW(&windowClass);
    RemoveState(); // a killed predecessor leaves its own behind, which must not be read once this window can be found
    CreateWindowExW(WS_EX_CONTROLPARENT, className.c_str(), L"Color Lens", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                    CW_USEDEFAULT, CW_USEDEFAULT, nullptr, nullptr, instance, this);
    if (!window_) return 1;
    ShowWindow(window_, showCommand);
    RunCommandLine(GetCommandLineW());

    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0)) {
        if (OnKey(message) || IsDialogMessageW(window_, &message)) continue;
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return 0;
}

LRESULT CALLBACK App::WindowProcedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_NCCREATE) {
        const auto app = static_cast<App*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        app->window_ = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
    }
    const auto app = reinterpret_cast<App*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    return app ? app->OnMessage(message, wParam, lParam) : DefDlgProcW(window, message, wParam, lParam);
}

void App::OnCreate() {
    settings_ = savedSettings_ = LoadSettings();
    view_.Create(window_);
    view_.ApplyScale(GetDpiForWindow(window_));
    ShowSettings();
    view_.SetShortcut(settings_.shortcut);
    ShowRunning();
    RefreshWindows();
    view_.SetStatus(kReady);
    RegisterShortcut();

    const RECT area = WorkArea(window_);
    const SIZE size = view_.StandardWindowSize();
    RECT r;
    GetWindowRect(window_, &r);
    const int width = std::min(size.cx, area.right - area.left), height = std::min(size.cy, area.bottom - area.top);
    SetWindowPos(window_, nullptr, std::clamp(r.left, area.left, area.right - width), std::clamp(r.top, area.top, area.bottom - height),
                 width, height, SWP_NOZORDER | SWP_NOACTIVATE);
}

LRESULT App::OnMessage(UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_CREATE: OnCreate(); return 0;
    case WM_SIZE:
        if (wParam != SIZE_MINIMIZED) view_.Arrange();
        return 0;
    case WM_GETMINMAXINFO: {
        const RECT area = WorkArea(window_);
        const SIZE size = view_.MinimumWindowSize();
        reinterpret_cast<MINMAXINFO*>(lParam)->ptMinTrackSize = {std::min(size.cx, area.right - area.left),
                                                                 std::min(size.cy, area.bottom - area.top)};
        return 0;
    }
    case WM_DPICHANGED: OnScaleChange(HIWORD(wParam), reinterpret_cast<const RECT*>(lParam)); return 0;
    case WM_SETTINGCHANGE:
        if (wParam == SPI_SETNONCLIENTMETRICS) OnScaleChange(GetDpiForWindow(window_), nullptr); // another text size
        return 0;
    case WM_SYSCOLORCHANGE:
        view_.ForwardToControls(message, wParam, lParam);
        view_.SetPair(settings_.pair, settings_.choice.severity);
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(wParam) != WA_INACTIVE) RefreshWindows();
        break; // DefDlgProc restores the focus
    case WM_COMMAND: OnCommand(LOWORD(wParam), HIWORD(wParam)); return 0;
    case WM_NOTIFY: return OnNotify(*reinterpret_cast<const NMHDR*>(lParam));
    case WM_HSCROLL:
        if (settings_.choice.severity != view_.Severity()) {
            settings_.choice.severity = view_.Severity();
            ApplyChoice();
        }
        return 0;
    case WM_TIMER: OnTimer(wParam); return 0;
    case WM_HOTKEY:
        // While the shortcut is being typed into its box, it does not act.
        if (wParam == kShortcutId && !view_.ShortcutHasFocus()) Toggle();
        return 0;
    case WM_DROPFILES: MakeSheets(DroppedFiles(reinterpret_cast<HDROP>(wParam)), ExistingSheet::Keep); return 0;
    case WM_COPYDATA: {
        const auto& data = *reinterpret_cast<const COPYDATASTRUCT*>(lParam);
        if (data.dwData != kCommandLineMessage || !data.lpData) return FALSE;
        auto line = std::make_unique<std::wstring>(static_cast<const wchar_t*>(data.lpData), data.cbData / sizeof(wchar_t));
        if (PostMessageW(window_, kRunCommandLine, 0, reinterpret_cast<LPARAM>(line.get()))) line.release();
        return TRUE;
    }
    case kRunCommandLine: RunCommandLine(*std::unique_ptr<std::wstring>(reinterpret_cast<std::wstring*>(lParam))); return 0;
    case kRunControl:
        if (wParam == kStart) Start();
        else if (wParam == kStop) Stop();
        else if (wParam == kSheetFromWindow) MakeSheetFromWindow();
        return 0;
    case kTargetClosed:
    case kDrawingFailed:
        if (reinterpret_cast<HWND>(wParam) == windowLens_.Target() && windowLens_.Running()) {
            Stop();
            view_.SetStatus(message == kTargetClosed ? L"Stopped: the window was closed."
                                                     : L"Stopped: the graphics device was lost. Start again to continue.");
            RefreshWindows();
        }
        return 0;
    case WM_ENDSESSION:
        if (wParam) OnClose();
        return 0;
    case WM_CLOSE:
        OnClose();
        DestroyWindow(window_);
        return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefDlgProcW(window_, message, wParam, lParam);
}

void App::OnClose() {
    SaveNow();
    windowLens_.Stop();
    screenLens_.Stop();
    UnregisterHotKey(window_, kShortcutId);
    RemoveState();
}

void App::OnScaleChange(UINT dpi, const RECT* suggested) {
    view_.ApplyScale(dpi);
    view_.SetPair(settings_.pair, settings_.choice.severity);
    if (suggested)
        SetWindowPos(window_, nullptr, suggested->left, suggested->top, suggested->right - suggested->left,
                     suggested->bottom - suggested->top, SWP_NOZORDER | SWP_NOACTIVATE);
    view_.Arrange();
}

void App::OnCommand(int id, int notification) {
    if (id >= kVisionFirst && id < kVisionFirst + static_cast<int>(kVisions.size())) {
        settings_.choice.vision = static_cast<Vision>(id - kVisionFirst);
        ApplyChoice();
        return;
    }
    switch (id) {
    case kTargetWindow:
    case kTargetScreen:
        settings_.screen = id == kTargetScreen;
        ApplyChoice();
        break;
    case kRefresh: RefreshWindows(); break;
    case kPick: StartPicking(); break;
    case kSimulate:
    case kCorrect:
        // Without a correction, "Simulate" is not a decision; the earlier one comes back with the next vision type.
        if (CanCorrect(settings_.choice.vision)) settings_.choice.mode = id == kCorrect ? Mode::Correct : Mode::Simulate;
        ApplyChoice();
        break;
    case kCompare:
        settings_.compare = view_.Checked(kCompare);
        ApplyChoice();
        break;
    // Queued: a capture can be neither started nor stopped while a message from another process, such as a screen reader,
    // is being handled.
    case kStart:
    case kStop:
    case kSheetFromWindow: PostMessageW(window_, kRunControl, id, 0); break;
    case kShortcut:
        if (notification == EN_CHANGE && settings_.shortcut != view_.Shortcut()) {
            settings_.shortcut = view_.Shortcut();
            view_.SetStatus(L"");
            RegisterShortcut();
            SaveSoon();
        }
        break;
    case kColorA: PickPairColor(settings_.pair.a); break;
    case kColorB: PickPairColor(settings_.pair.b); break;
    case kSheetFromImage: ChooseImages(); break;
    case kSheetCorrections:
        settings_.sheetCorrections = view_.Checked(kSheetCorrections);
        SaveSoon();
        break;
    case kSheetOpen:
        settings_.openSheet = view_.Checked(kSheetOpen);
        SaveSoon();
        break;
    }
}

LRESULT App::OnNotify(const NMHDR& header) {
    if (header.idFrom == kWindowList && header.code == NM_DBLCLK && !settings_.screen && view_.SelectedWindow()) {
        // While a filter runs, this moves it to the other window.
        PostMessageW(window_, kRunControl, kStart, 0);
    }
    return 0;
}

bool App::OnKey(const MSG& message) {
    if (message.message != WM_KEYDOWN || view_.ShortcutHasFocus()) return false;
    for (const int modifier : {VK_CONTROL, VK_MENU, VK_SHIFT})
        if (GetKeyState(modifier) < 0) return false;
    if (message.wParam == VK_F5) {
        RefreshWindows();
        return true;
    }
    const int digit = static_cast<int>(message.wParam) - (message.wParam >= VK_NUMPAD1 ? VK_NUMPAD1 : '1');
    if (digit < 0 || digit >= static_cast<int>(kVisions.size())) return false;
    settings_.choice.vision = kVisions[digit];
    ApplyChoice();
    return true;
}

void App::OnTimer(UINT_PTR timer) {
    if (timer == kSaveTimer) {
        SaveNow();
    } else if (timer == kStateTimer) {
        PublishState();
    } else if (timer == kPickTimer) {
        if (--pickCountdown_ > 0) view_.SetStatus(std::format(L"Bring the window to the front: {}\u2026", pickCountdown_));
        else FinishPicking();
    }
}

// --- windows ------------------------------------------------------------------------------------------------------

// Keeps the selection by window, not by row. When the selected window is gone nothing is selected, so that a filter
// never starts on another window by itself.
void App::RefreshWindows(HWND select) {
    std::vector<WindowInfo> windows = ListWindows();
    if (!only_.empty()) std::erase_if(windows, [&](const WindowInfo& window) { return !MatchesText(window, only_); });
    const HWND selected = select ? select : view_.SelectedWindow();
    const auto same = [](const WindowInfo& a, const WindowInfo& b) { return a.handle == b.handle && a.title == b.title; };
    if (!std::ranges::equal(windows, windows_, same) || selected != view_.SelectedWindow()) {
        windows_ = std::move(windows);
        view_.SetWindows(windows_, selected);
    }
    view_.MarkFiltered(windowLens_.Target());
}

void App::StartPicking() {
    pickCountdown_ = kPickSeconds;
    view_.SetStatus(std::format(L"Bring the window to the front: {}\u2026", pickCountdown_));
    SetTimer(window_, kPickTimer, 1000, nullptr);
}

void App::FinishPicking() {
    KillTimer(window_, kPickTimer);
    const HWND foreground = GetForegroundWindow();
    const HWND picked = foreground ? GetAncestor(foreground, GA_ROOTOWNER) : nullptr;
    if (picked) RefreshWindows(picked);
    if (picked && view_.SelectedWindow() == picked) {
        view_.SetStatus(L"Selected: " + WindowTitle(picked));
        SetForegroundWindow(window_);
    } else {
        view_.SetStatus(L"The window in front cannot be selected. Choose one from the list.");
    }
}

// --- the live filter ----------------------------------------------------------------------------------------------

bool App::TryStart(std::string& error) {
    Stop();
    if (settings_.screen) {
        if (!screenLens_.Start(MakeSingleMatrix(ActiveChoice()), error)) return false;
        view_.SetStatus(L"Filtering the whole screen.");
        return true;
    }
    const HWND target = view_.SelectedWindow();
    if (!target || !IsWindow(target)) {
        RefreshWindows();
        error = "select a window first";
        return false;
    }
    const WindowLens::Events events{window_, kTargetClosed, kDrawingFailed};
    if (!windowLens_.Start(target, {MakeFilter(ActiveChoice()), ActiveCompare()}, events, error)) return false;
    const auto window = std::ranges::find(windows_, target, &WindowInfo::handle);
    if (window != windows_.end()) view_.SetStatus(L"Filtering: " + Describe(*window));
    return true;
}

void App::Start() {
    std::string error;
    if (!TryStart(error)) view_.SetStatus(L"Not started: " + Wide(error) + L".");
    ShowRunning();
}

void App::Stop() {
    if (!Running()) return;
    windowLens_.Stop();
    screenLens_.Stop();
    view_.SetStatus(L"Stopped.");
    ShowRunning();
}

void App::Toggle() {
    if (Running()) Stop();
    else Start();
}

void App::ShowRunning() {
    view_.SetRunning(Running());
    view_.MarkFiltered(windowLens_.Target());
    PublishState();
}

void App::ApplyChoice() {
    windowLens_.SetView({MakeFilter(ActiveChoice()), ActiveCompare()});
    screenLens_.SetMatrix(MakeSingleMatrix(ActiveChoice()));
    ShowSettings();
    PublishState();
    SaveSoon();
}

void App::ShowSettings() {
    view_.SetTargetIsScreen(settings_.screen);
    view_.SetChoice(ActiveChoice());
    view_.SetCompare(ActiveCompare(), !settings_.screen);
    view_.SetChecked(kSheetCorrections, settings_.sheetCorrections);
    view_.SetChecked(kSheetOpen, settings_.openSheet);
    view_.SetPair(settings_.pair, settings_.choice.severity);
}

FilterChoice App::ActiveChoice() const {
    FilterChoice choice = settings_.choice;
    if (!CanCorrect(choice.vision)) choice.mode = Mode::Simulate;
    return choice;
}

bool App::ActiveCompare() const { return settings_.compare && !settings_.screen; }

void App::RegisterShortcut() {
    UnregisterHotKey(window_, kShortcutId);
    const WORD shortcut = settings_.shortcut;
    if (LOBYTE(shortcut) == 0) return;
    if (!RegisterHotKey(window_, kShortcutId, ShortcutModifiers(shortcut), LOBYTE(shortcut)))
        view_.SetStatus(L"The shortcut key is used by another program. Choose another one.");
}

// --- comparison sheets and colors ---------------------------------------------------------------------------------

SheetOptions App::CurrentSheetOptions() const {
    SheetOptions options;
    options.severity = settings_.choice.severity;
    options.correct = settings_.sheetCorrections;
    return options;
}

void App::MakeSheets(const std::vector<std::wstring>& paths, ExistingSheet existing) {
    const WaitCursor wait;
    ReportSheets(SheetsFromFiles(paths, CurrentSheetOptions(), existing));
}

void App::MakeSheetFromWindow() {
    const HWND window = view_.SelectedWindow();
    if (!window) {
        view_.SetStatus(L"Select a window first.");
        return;
    }
    const WaitCursor wait;
    ReportSheets(SheetFromWindow(window, CurrentSheetOptions()));
}

void App::ReportSheets(const SheetOutcome& outcome) {
    view_.SetStatus(outcome.Message());
    if (outcome.made > 0 && settings_.openSheet)
        ShellExecuteW(window_, L"open", outcome.lastSheet.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

void App::ChooseImages() {
    std::wstring file(32768, L'\0');
    OPENFILENAMEW dialog{sizeof(dialog)};
    dialog.hwndOwner = window_;
    dialog.lpstrFilter = L"Images\0*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.tif;*.tiff;*.webp\0All files\0*.*\0";
    dialog.lpstrFile = file.data();
    dialog.nMaxFile = static_cast<DWORD>(file.size());
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
    if (GetOpenFileNameW(&dialog)) MakeSheets({file.c_str()}, ExistingSheet::Keep);
}

void App::PickPairColor(Rgb& color) {
    static COLORREF custom[16] = {};
    CHOOSECOLORW dialog{sizeof(dialog)};
    dialog.hwndOwner = window_;
    dialog.rgbResult = RGB(color >> 16 & 255, color >> 8 & 255, color & 255);
    dialog.lpCustColors = custom;
    dialog.Flags = CC_FULLOPEN | CC_RGBINIT;
    if (!ChooseColorW(&dialog)) return;
    color = static_cast<Rgb>(GetRValue(dialog.rgbResult) << 16 | GetGValue(dialog.rgbResult) << 8 | GetBValue(dialog.rgbResult));
    view_.SetPair(settings_.pair, settings_.choice.severity);
    SaveSoon();
}

// --- settings, state and commands ---------------------------------------------------------------------------------

// Shortly after every change, so that nothing is lost when the program is ended from outside.
void App::SaveSoon() { SetTimer(window_, kSaveTimer, kSaveDelay, nullptr); }

void App::SaveNow() {
    KillTimer(window_, kSaveTimer);
    if (settings_ == savedSettings_) return;
    const bool failedBefore = std::exchange(saveFailed_, !SaveSettings(settings_));
    if (!saveFailed_) {
        savedSettings_ = settings_;
        return;
    }
    // Often another program only has the file open for a moment.
    SetTimer(window_, kSaveTimer, kSaveRetryDelay, nullptr);
    if (!failedBefore) view_.SetStatus(L"The settings cannot be saved.");
}

void App::PublishState() {
    std::string target = "null";
    if (screenLens_.Running()) {
        target = "\"screen\"";
    } else if (const HWND window = windowLens_.Target()) {
        target = std::format("\"window\",\"hwnd\":\"{}\",\"title\":{}", HandleText(window), JsonString(WindowTitle(window)));
    }
    state_ = std::format("{{\"running\":{},\"target\":{},\"filter\":\"{}\",\"severity\":{},\"mode\":\"{}\",\"compare\":{},"
                           "\"gui_hwnd\":\"{}\"}}",
                           Running(), target, VisionCode(settings_.choice.vision), settings_.choice.severity,
                           ModeCode(ActiveChoice().mode), ActiveCompare(), HandleText(window_));
    // Until it works, `status` goes on reading what was true before.
    if (WriteState(state_)) KillTimer(window_, kStateTimer);
    else SetTimer(window_, kStateTimer, kStateRetryDelay, nullptr);
}

void App::RunCommandLine(const std::wstring& commandLine) {
    std::string error;
    const auto command = ParseGuiCommand(commandLine.c_str(), error);
    if (command) Execute(*command, error);
    if (!error.empty()) view_.SetStatus(L"Not done: " + Wide(error) + L".");
    if (command && command->request) WriteReply(*command->request, {error, state_});
}

void App::Execute(const GuiCommand& command, std::string& error) {
    if (command.quit) {
        PostMessageW(window_, WM_CLOSE, 0, 0);
        return;
    }
    if (command.only) {
        only_ = *command.only;
        RefreshWindows();
    }
    // Everything is checked before anything changes: a command that cannot be carried out leaves a running filter alone.
    const bool changesTarget = command.screen || !command.target.Empty();
    if (command.mode == Mode::Correct && !CanCorrect(command.vision.value_or(settings_.choice.vision))) {
        error = kNoCorrection;
        return;
    }
    if (command.compare == true && !changesTarget && settings_.screen) {
        error = kNoScreenCompare;
        return;
    }
    HWND window = nullptr;
    if (!command.target.Empty()) {
        window = FindWindowBy(command.target, error);
        if (!window) return;
        RefreshWindows();
        if (std::ranges::find(windows_, window, &WindowInfo::handle) == windows_.end()) {
            error = "this window cannot be selected";
            return;
        }
    }
    if (command.stop || changesTarget) Stop();
    if (window) RefreshWindows(window);
    if (changesTarget) settings_.screen = command.screen;
    if (command.vision) settings_.choice.vision = *command.vision;
    if (command.mode) settings_.choice.mode = *command.mode;
    if (command.severity) settings_.choice.severity = *command.severity;
    if (command.compare) settings_.compare = *command.compare;
    ApplyChoice();
    if (command.start && !Running()) {
        TryStart(error);
        ShowRunning();
    }
    // The caller chose this image by name, so a sheet of an earlier run is replaced, as on the command line.
    if (!command.images.empty()) MakeSheets(command.images, ExistingSheet::Replace);
}
