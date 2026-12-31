#pragma once
#include <windows.h>

#include <string>
#include <vector>

struct WindowInfo {
    HWND handle = nullptr;
    DWORD processId = 0;
    std::wstring title;
    std::wstring process;
};

// What a caller knows about a window. Every filled field has to match; title and process are case-insensitive
// substrings.
struct WindowQuery {
    std::wstring handle;
    std::wstring title;
    std::wstring process;
    bool Empty() const { return handle.empty() && title.empty() && process.empty(); }
};

std::string HandleText(HWND window); // "0x1A2B3C"
std::wstring WindowTitle(HWND window);

bool IsSelectable(HWND window); // a visible top-level window that a person would call a window
std::vector<WindowInfo> ListWindows(); // front to back
bool MatchesText(const WindowInfo& window, const std::wstring& text); // text in the title or the process name

HWND FindWindowBy(const WindowQuery& query, std::string& error); // the frontmost match
