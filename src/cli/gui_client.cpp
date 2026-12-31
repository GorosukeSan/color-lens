#include "cli/gui_client.h"

#include <windows.h>

#include "core/files.h"
#include "core/gui_channel.h"
#include "core/text.h"

namespace {

constexpr DWORD kReplyTimeout = 10'000;
constexpr DWORD kPollInterval = 30;

bool Launch(const std::wstring& arguments, std::string& error) {
    const std::wstring program = ProgramDirectory() + L"\\ColorLens.exe";
    std::wstring commandLine = QuoteArgument(program) + arguments;
    STARTUPINFOW startup{sizeof(startup)};
    startup.dwFlags = STARTF_USESHOWWINDOW;
    startup.wShowWindow = SW_SHOWMINNOACTIVE; // the person at the screen keeps the focus
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(program.c_str(), commandLine.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &process)) {
        error = "cannot start " + Utf8(program);
        return false;
    }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return true;
}

} // namespace

std::string AskGui(const std::wstring& arguments, WhenClosed whenClosed, std::string& error) {
    const int request = static_cast<int>((GetCurrentProcessId() * 2654435761u ^ GetTickCount()) & 0x7FFFFFFF);
    const std::wstring withRequest = arguments + L" --request " + std::to_wstring(request);
    if (const HWND gui = FindGui()) {
        if (!SendCommandLine(gui, L"ColorLens.exe" + withRequest)) {
            error = "the GUI did not accept the command";
            return {};
        }
    } else if (whenClosed == WhenClosed::Fail) {
        error = "ColorLens GUI is not running";
        return {};
    } else if (!Launch(withRequest, error)) {
        return {};
    }
    const ULONGLONG deadline = GetTickCount64() + kReplyTimeout;
    std::optional<Reply> reply;
    while (!(reply = TakeReply(request))) {
        if (GetTickCount64() > deadline) {
            error = "no answer from the GUI";
            return {};
        }
        Sleep(kPollInterval);
    }
    error = reply->error;
    return reply->state;
}

bool QuitGui() {
    const HWND gui = FindGui();
    if (!gui) return true;
    PostMessageW(gui, WM_CLOSE, 0, 0);
    for (int i = 0; i < 40 && IsWindow(gui); ++i) Sleep(100);
    return !IsWindow(gui);
}
