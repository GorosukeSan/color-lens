#include "core/windows_list.h"

#include <dwmapi.h>

#include <cwchar>
#include <format>

#include "core/files.h"
#include "core/gui_channel.h"
#include "core/text.h"

namespace {

bool Contains(const std::wstring& text, const std::wstring& part) {
    return Lower(text).find(Lower(part)) != std::wstring::npos;
}

std::wstring ProcessName(DWORD processId) {
    const HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, processId);
    if (!process) return {};
    std::wstring path(32768, L'\0');
    DWORD length = static_cast<DWORD>(path.size());
    if (!QueryFullProcessImageNameW(process, 0, path.data(), &length)) length = 0;
    CloseHandle(process);
    path.resize(length);
    return FileName(path);
}

} // namespace

std::string HandleText(HWND window) { return std::format("0x{:X}", reinterpret_cast<uintptr_t>(window)); }

std::wstring WindowTitle(HWND window) {
    wchar_t title[512] = L"";
    GetWindowTextW(window, title, ARRAYSIZE(title));
    return title;
}

bool IsSelectable(HWND window) {
    if (!IsWindowVisible(window) || GetWindow(window, GW_OWNER)) return false;
    if (GetWindowLongW(window, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) return false;
    BOOL cloaked = FALSE; // windows on another virtual desktop, suspended store apps
    DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked));
    if (cloaked || GetWindowTextLengthW(window) == 0) return false;
    wchar_t windowClass[64] = L"";
    GetClassNameW(window, windowClass, ARRAYSIZE(windowClass));
    return !std::wstring_view(windowClass).starts_with(kWindowClassPrefix);
}

std::vector<WindowInfo> ListWindows() {
    std::vector<WindowInfo> windows;
    EnumWindows(
        [](HWND window, LPARAM list) -> BOOL {
            if (!IsSelectable(window)) return TRUE;
            WindowInfo info{window, 0, WindowTitle(window), {}};
            GetWindowThreadProcessId(window, &info.processId);
            info.process = ProcessName(info.processId);
            reinterpret_cast<std::vector<WindowInfo>*>(list)->push_back(std::move(info));
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&windows));
    return windows;
}

bool MatchesText(const WindowInfo& window, const std::wstring& text) {
    return Contains(window.title, text) || Contains(window.process, text);
}

HWND FindWindowBy(const WindowQuery& query, std::string& error) {
    if (query.Empty()) {
        error = "give hwnd, title or process";
        return nullptr;
    }
    HWND wanted = nullptr;
    if (!query.handle.empty()) {
        wchar_t* end = nullptr;
        wanted = reinterpret_cast<HWND>(static_cast<uintptr_t>(std::wcstoull(query.handle.c_str(), &end, 0)));
        if (*end != L'\0' || !IsWindow(wanted)) {
            error = "no window with hwnd " + Utf8(query.handle);
            return nullptr;
        }
        if (query.title.empty() && query.process.empty()) return wanted;
    }
    for (const WindowInfo& window : ListWindows()) {
        if (wanted && window.handle != wanted) continue;
        if (Contains(window.title, query.title) && Contains(window.process, query.process)) return window.handle;
    }
    error = "no visible window matches";
    return nullptr;
}
