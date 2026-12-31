// ColorLens: the GUI. Only one runs at a time; a second start hands its command line to the first one and ends.
#include <windows.h>

#include <commctrl.h>
#include <winrt/base.h>

#include "core/gui_channel.h"
#include "core/options.h"
#include "gui/app.h"
#include "gui/command.h"

namespace {

bool HandToRunningGui() {
    const HWND gui = FindGui();
    if (!gui) return false;
    const bool plainStart = SplitCommandLine(GetCommandLineW()).empty();
    if (plainStart) {
        if (IsIconic(gui)) ShowWindow(gui, SW_RESTORE);
        SetForegroundWindow(gui);
        return true;
    }
    return SendCommandLine(gui, PortableCommandLine(GetCommandLineW()));
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, LPWSTR, int showCommand) {
    const winrt::handle mutex(CreateMutexW(nullptr, FALSE, GuiMutexName().c_str()));
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        for (int i = 0; i < 50; ++i) { // the first one may still be starting
            if (HandToRunningGui()) return 0;
            Sleep(100);
        }
        return 1;
    }
    winrt::init_apartment(winrt::apartment_type::single_threaded);
    const INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_STANDARD_CLASSES | ICC_LISTVIEW_CLASSES | ICC_BAR_CLASSES |
                                                              ICC_HOTKEY_CLASS};
    InitCommonControlsEx(&controls);
    App app;
    return app.Run(instance, showCommand);
}
