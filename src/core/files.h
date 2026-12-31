#pragma once
#include <string>

// COLOR_LENS_HOME moves the settings, the state and the pictures into one folder, and lets that copy run beside the
// normal one. Empty when it is not set.
std::wstring HomeOverride();

std::wstring DataDirectory();     // %LOCALAPPDATA%\ColorLensOpen
std::wstring PicturesDirectory(); // Pictures\ColorLensOpen
std::wstring ProgramDirectory();

std::wstring FullPath(const std::wstring& path);
std::wstring FileName(const std::wstring& path);
std::wstring WithoutExtension(const std::wstring& path);
bool HasExtension(const std::wstring& path, const std::wstring& extension); // extension: L".png", in lower case
std::wstring TimeStamp(); // yyyyMMdd_HHmmss

// Readers see either the old text or the new one, never half of it. Tries for a moment only when the file is in
// use, because the GUI calls this between two messages.
bool WriteFileAtomic(const std::wstring& path, const std::string& text);
std::string ReadTextFile(const std::wstring& path); // empty when it cannot be read
