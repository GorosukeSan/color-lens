#pragma once
#include <windows.h>

#include <string>
#include <vector>

#include "core/windows_list.h"
#include "gui/command.h"
#include "gui/settings.h"
#include "gui/sheet_files.h"
#include "gui/view.h"
#include "overlay/screen_lens.h"
#include "overlay/window_lens.h"

// The behaviour of the GUI: keeps the settings, runs the filters and answers to the controls and to other processes.
class App {
public:
    int Run(HINSTANCE instance, int showCommand);

private:
    static LRESULT CALLBACK WindowProcedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
    LRESULT OnMessage(UINT message, WPARAM wParam, LPARAM lParam);
    void OnCreate();
    void OnCommand(int id, int notification);
    LRESULT OnNotify(const NMHDR& header);
    void OnTimer(UINT_PTR timer);
    void OnScaleChange(UINT dpi, const RECT* suggested);
    bool OnKey(const MSG& message); // keys without a menu: 1-5 and F5
    void OnClose();

    bool Running() const { return windowLens_.Running() || screenLens_.Running(); }
    void Start();
    bool TryStart(std::string& error);
    void Stop();
    void Toggle();
    void ShowRunning();

    void ApplyChoice(); // after a change of vision type, mode, severity or compare
    void ShowSettings();
    FilterChoice ActiveChoice() const; // the settings without what the vision type or the target cannot do
    bool ActiveCompare() const;
    void RefreshWindows(HWND select = nullptr);
    void StartPicking();
    void FinishPicking();

    SheetOptions CurrentSheetOptions() const;
    void MakeSheets(const std::vector<std::wstring>& paths, ExistingSheet existing);
    void MakeSheetFromWindow();
    void ReportSheets(const SheetOutcome& outcome);
    void ChooseImages();
    void PickPairColor(Rgb& color);

    void RegisterShortcut(); // says so in the status bar when it is not available
    void SaveSoon();
    void SaveNow();
    void PublishState();
    void RunCommandLine(const std::wstring& commandLine);
    void Execute(const GuiCommand& command, std::string& error);

    HWND window_ = nullptr;
    View view_;
    Settings settings_;
    Settings savedSettings_;
    bool saveFailed_ = false;
    std::string state_; // as published last
    std::vector<WindowInfo> windows_;
    std::wstring only_;
    WindowLens windowLens_;
    ScreenLens screenLens_;
    int pickCountdown_ = 0;
};
