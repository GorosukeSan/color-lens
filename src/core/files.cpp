#include "core/files.h"

#include <windows.h>

#include <shlobj.h>

#include <format>
#include <fstream>

#include "core/text.h"

namespace {

constexpr wchar_t kFolderName[] = L"ColorLensOpen";
constexpr int kReplaceAttempts = 3;
constexpr DWORD kReplaceInterval = 10;

std::wstring EnvironmentText(const wchar_t* name) {
    std::wstring value(GetEnvironmentVariableW(name, nullptr, 0), L'\0');
    if (!value.empty()) value.resize(GetEnvironmentVariableW(name, value.data(), static_cast<DWORD>(value.size())));
    return value;
}

std::wstring HomeOr(REFKNOWNFOLDERID folder) {
    if (std::wstring home = HomeOverride(); !home.empty()) return home;
    PWSTR base = nullptr;
    std::wstring path;
    if (SUCCEEDED(SHGetKnownFolderPath(folder, KF_FLAG_CREATE, nullptr, &base))) path = base;
    CoTaskMemFree(base);
    path = path + L"\\" + kFolderName;
    CreateDirectoryW(path.c_str(), nullptr);
    return path;
}

} // namespace

std::wstring HomeOverride() {
    std::wstring home = EnvironmentText(L"COLOR_LENS_HOME");
    if (home.empty()) return {};
    home = FullPath(home);
    while (home.size() > 3 && (home.back() == L'\\' || home.back() == L'/')) home.pop_back();
    SHCreateDirectoryExW(nullptr, home.c_str(), nullptr);
    return home;
}

std::wstring DataDirectory() { return HomeOr(FOLDERID_LocalAppData); }
std::wstring PicturesDirectory() { return HomeOr(FOLDERID_Pictures); }

std::wstring ProgramDirectory() {
    std::wstring path(MAX_PATH, L'\0');
    DWORD length = 0;
    while ((length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()))) == path.size())
        path.resize(path.size() * 2);
    path.resize(length);
    return path.substr(0, path.find_last_of(L"\\/"));
}

std::wstring FullPath(const std::wstring& path) {
    std::wstring full(GetFullPathNameW(path.c_str(), 0, nullptr, nullptr), L'\0');
    if (full.empty()) return path;
    full.resize(GetFullPathNameW(path.c_str(), static_cast<DWORD>(full.size()), full.data(), nullptr));
    return full;
}

std::wstring FileName(const std::wstring& path) { return path.substr(path.find_last_of(L"\\/") + 1); }

std::wstring WithoutExtension(const std::wstring& path) {
    const size_t dot = path.find_last_of(L'.');
    const size_t slash = path.find_last_of(L"\\/");
    const bool hasExtension = dot != std::wstring::npos && (slash == std::wstring::npos || dot > slash);
    return hasExtension ? path.substr(0, dot) : path;
}

std::wstring TimeStamp() {
    SYSTEMTIME t;
    GetLocalTime(&t);
    return std::format(L"{:04}{:02}{:02}_{:02}{:02}{:02}", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
}

bool WriteFileAtomic(const std::wstring& path, const std::string& text) {
    const std::wstring temporary = path + L".tmp";
    {
        std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
        file.write(text.data(), static_cast<std::streamsize>(text.size()));
        file.close();
        if (!file) return false;
    }
    // A file that somebody has open, such as a virus scanner, cannot be replaced until it is closed.
    for (int attempt = 0; attempt < kReplaceAttempts; ++attempt) {
        if (MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) return true;
        const DWORD reason = GetLastError();
        if (reason != ERROR_ACCESS_DENIED && reason != ERROR_SHARING_VIOLATION) break;
        Sleep(kReplaceInterval);
    }
    DeleteFileW(temporary.c_str());
    return false;
}

std::string ReadTextFile(const std::wstring& path) {
    // Shared for deletion too, so that a reader never keeps the writer from replacing the file.
    const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                    OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return {};
    std::string text;
    char buffer[4096];
    DWORD count = 0;
    while (ReadFile(file, buffer, sizeof(buffer), &count, nullptr) && count > 0) text.append(buffer, count);
    CloseHandle(file);
    return text;
}

bool HasExtension(const std::wstring& path, const std::wstring& extension) {
    return Lower(path.substr(WithoutExtension(path).size())) == extension;
}
