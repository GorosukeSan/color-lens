#pragma once
#include <windows.h>

#include <string>
#include <string_view>

std::wstring Wide(std::string_view utf8);
std::string Utf8(std::wstring_view text);
std::wstring Lower(std::wstring text);

// A JSON string literal, quotes included.
std::string JsonString(std::wstring_view text);

// "what (0x80070005)"
std::string ErrorText(std::string_view what, HRESULT result);

// Quotes one argument so that CommandLineToArgvW gives it back unchanged.
std::wstring QuoteArgument(std::wstring_view argument);
