#include "core/options.h"

#include <windows.h>

#include <shellapi.h>

#include <algorithm>
#include <cwchar>
#include <format>
#include <memory>

#include "core/text.h"

namespace {

const Option* FindOption(std::span<const Option> options, std::wstring_view argument) {
    if (!argument.starts_with(L"--")) return nullptr;
    const auto found = std::ranges::find(options, argument.substr(2), &Option::name);
    return found == options.end() ? nullptr : &*found;
}

std::optional<int> ParseInteger(const std::wstring& text) {
    wchar_t* end = nullptr;
    const long value = std::wcstol(text.c_str(), &end, 10);
    if (text.empty() || *end != L'\0') return std::nullopt;
    return static_cast<int>(value);
}

} // namespace

OptionList Join(std::initializer_list<OptionList> lists) {
    OptionList joined;
    for (const OptionList& list : lists) joined.insert(joined.end(), list.begin(), list.end());
    return joined;
}

std::string Usage(std::span<const Option> options) {
    std::string text;
    for (const Option& option : options) {
        text += " [--" + Utf8(option.name);
        if (option.type != OptionType::Flag) text += " " + std::string(option.value);
        text += "]";
    }
    return text;
}

std::wstring ParsedOptions::Text(std::wstring_view name, std::wstring_view fallback) const {
    const auto found = values_.find(name);
    return found == values_.end() ? std::wstring(fallback) : found->second;
}

int ParsedOptions::Integer(std::wstring_view name, int fallback) const {
    const auto found = values_.find(name);
    return found == values_.end() ? fallback : ParseInteger(found->second).value_or(fallback);
}

std::optional<ParsedOptions> ParseOptions(std::span<const std::wstring> arguments, std::span<const Option> options,
                                          size_t maximumPositionals, std::string& error) {
    ParsedOptions parsed;
    for (size_t i = 0; i < arguments.size(); ++i) {
        const std::wstring& argument = arguments[i];
        if (!argument.starts_with(L"-")) {
            if (parsed.positionals_.size() == maximumPositionals) {
                error = "unexpected argument: " + Utf8(argument);
                return std::nullopt;
            }
            parsed.positionals_.push_back(argument);
            continue;
        }
        const Option* option = FindOption(options, argument);
        if (!option) {
            error = "unknown option: " + Utf8(argument);
            return std::nullopt;
        }
        std::wstring value;
        if (option->type != OptionType::Flag) {
            // A known option in the place of the value means that the value was forgotten.
            if (i + 1 >= arguments.size() || FindOption(options, arguments[i + 1])) {
                error = Utf8(argument) + " needs a value";
                return std::nullopt;
            }
            value = arguments[++i];
        }
        if (option->type == OptionType::Integer) {
            const std::optional<int> number = ParseInteger(value);
            if (!number || *number < option->minimum || *number > option->maximum) {
                error = std::format("{} must be a whole number from {} to {}", Utf8(argument), option->minimum, option->maximum);
                return std::nullopt;
            }
        }
        parsed.values_[std::wstring(option->name)] = value;
    }
    for (const Option& option : options) {
        if (option.excludes.empty() || !parsed.Has(option.name) || !parsed.Has(option.excludes)) continue;
        error = "--" + Utf8(option.name) + " and --" + Utf8(option.excludes) + " exclude each other";
        return std::nullopt;
    }
    return parsed;
}

std::wstring WriteOptions(const ParsedOptions& parsed, std::span<const Option> options) {
    std::wstring text;
    for (const Option& option : options) {
        if (!parsed.Has(option.name)) continue;
        text += L" --" + std::wstring(option.name);
        if (option.type != OptionType::Flag) text += L" " + QuoteArgument(parsed.Text(option.name));
    }
    return text;
}

std::vector<std::wstring> SplitCommandLine(const wchar_t* commandLine) {
    int count = 0;
    const std::unique_ptr<LPWSTR[], decltype(&LocalFree)> arguments(CommandLineToArgvW(commandLine, &count), LocalFree);
    std::vector<std::wstring> result;
    for (int i = 1; arguments && i < count; ++i) result.emplace_back(arguments[i]);
    return result;
}
